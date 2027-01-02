/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_instruction.h"
#include "chat_cardinal.h"
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
static const char *find(const char *s,const char *q){for(;*s;s++)if(at(s,q))return s;return NULL;}
static bool end(const char *s,const char *q){size_t a=strlen(s),b=strlen(q);return a>=b&&at(s+a-b,q);}
static void clean(char *s){size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='!'||s[n-1]=='?'))s[--n]=0;if(n>=3&&(!strcmp(s+n-3,"。")||!strcmp(s+n-3,"！")||!strcmp(s+n-3,"？")||!strcmp(s+n-3,"।")||!strcmp(s+n-3,"॥")))s[n-3]=0;}
void contract_free(OutContract *c){free(c->request);free(c->prefix);free(c->suffix);for(size_t i=0;i<c->rule_count;i++)free(c->rules[i].literal);*c=(OutContract){0};}
/* Retained author plans store the actual parsed contract rather than the
 * old formatted output. A new explicitly edited dimension replaces only
 * that dimension; unrelated conditions survive. */
bool contract_clone(const OutContract *c,OutContract *out){
    *out=*c;out->request=out->prefix=out->suffix=NULL;out->rule_count=0;memset(out->rules,0,sizeof(out->rules));
#define COPY(field) if(c->field&&!(out->field=chat_dup(c->field)))goto fail
    COPY(request);COPY(prefix);COPY(suffix);
    for(size_t i=0;i<c->rule_count;i++){OutRule *r=&out->rules[out->rule_count++];*r=c->rules[i];r->literal=chat_dup(c->rules[i].literal);if(c->rules[i].literal&&!r->literal)goto fail;}
#undef COPY
    return true;
fail:contract_free(out);return false;
}
void form_snapshot_free(FormSnapshot *s){free(s->base);contract_free(&s->format);*s=(FormSnapshot){0};}
bool form_snapshot_set(FormSnapshot *s,const char *base,const OutContract *format){
    FormSnapshot v={0};v.base=chat_dup(base);
    if(!v.base||(format&&!contract_clone(format,&v.format))){form_snapshot_free(&v);return false;}
    free(v.format.request);v.format.request=NULL;v.format.owner=0;v.format.additive=v.format.reset=v.format.deictic=v.format.status_owner=false;
    v.format.english=chat_is_english(base);
    form_snapshot_free(s);*s=v;return true;
}
static bool rule_same(const OutRule *a,const OutRule *b){
    if(a->scope!=b->scope||a->measure!=b->measure||a->unit!=b->unit)return false;
    if(!a->literal||!b->literal)return a->literal==b->literal;
    if(a->measure!=OM_WORD)return !strcmp(a->literal,b->literal);
    char *x=chat_uc_map(a->literal,strlen(a->literal),UC_TO_FOLD),*y=chat_uc_map(b->literal,strlen(b->literal),UC_TO_FOLD);
    bool equal=x&&y&&!strcmp(x,y);free(x);free(y);return equal;
}
static bool equal_range(const OutRange *a,const OutRange *b){return a->active==b->active&&(!a->active||(a->min==b->min&&a->max==b->max));}
static bool equal_literal(const char *a,const char *b){return (!a&&!b)||(a&&b&&!strcmp(a,b));}
bool form_snapshot_equal(const FormSnapshot *a,const FormSnapshot *b){
    if(!a||!b)return a==b;
    if(!equal_literal(a->base,b->base))return false;
    const OutContract *x=&a->format,*y=&b->format;
    if(x->handled!=y->handled||x->english!=y->english||x->json!=y->json||x->quoted!=y->quoted||
       x->no_comma!=y->no_comma||x->bullets!=y->bullets||x->numbered!=y->numbered||
       x->uppercase!=y->uppercase||x->lowercase!=y->lowercase||
       x->contradictory!=y->contradictory||x->unparsed_constraint!=y->unparsed_constraint||
       !equal_literal(x->prefix,y->prefix)||!equal_literal(x->suffix,y->suffix)||x->rule_count!=y->rule_count)return false;
    for(int j=0;j<OUT_UNITS;j++)if(!equal_range(&x->range[j],&y->range[j]))return false;
    for(size_t j=0;j<x->rule_count;j++){
        bool found=false;for(size_t k=0;k<y->rule_count;k++)if(rule_same(&x->rules[j],&y->rules[k])&&equal_range(&x->rules[j].range,&y->rules[k].range)){found=true;break;}
        if(!found)return false;
    }
    return true;
}
static bool rule_insert(OutContract *c,const OutRule *r,bool replace){
    for(size_t i=0;i<c->rule_count;i++)if(r->measure==OM_PARA_DIVIDER&&c->rules[i].measure==OM_PARA_DIVIDER&&!rule_same(&c->rules[i],r)){
        if(!replace){c->contradictory=c->handled=true;return true;}
        char *value=chat_dup(r->literal);if(!value)return false;
        free(c->rules[i].literal);c->rules[i]=*r;c->rules[i].literal=value;c->handled=true;return true;
    }
    for(size_t i=0;i<c->rule_count;i++)if(rule_same(&c->rules[i],r)){
        OutRange *v=&c->rules[i].range;
        if(replace)*v=r->range;else{if(r->range.min>v->min)v->min=r->range.min;if(r->range.max<v->max)v->max=r->range.max;}
        c->contradictory|=v->min>v->max;c->handled=true;return true;
    }
    if(c->rule_count==OUT_RULE_MAX){c->handled=c->unparsed_constraint=true;return true;}
    OutRule *next=&c->rules[c->rule_count];*next=*r;next->literal=chat_dup(r->literal);
    if(r->literal&&!next->literal)return false;
    c->rule_count++;c->handled=true;c->contradictory|=r->range.min>r->range.max;return true;
}
static bool contract_merge(OutContract *c,OutContract *v);
static bool contract_predicates(const OutContract *c){
    if(c->json||c->quoted||c->no_comma||c->bullets||c->numbered||c->uppercase||c->lowercase||c->prefix||c->suffix||c->rule_count)return true;
    for(size_t j=0;j<OUT_UNITS;j++)if(c->range[j].active)return true;
    return false;
}
bool contract_update(OutContract *c,const OutContract *change){
    OutContract next={0};if(!change->reset&&!contract_clone(c,&next))return false;
    if(change->additive){
        OutContract delta={0};if(!contract_clone(change,&delta))goto fail;
        bool ok=contract_merge(&next,&delta);contract_free(&delta);if(!ok)goto fail;
        next.english=change->english;
        goto adopted;
    }
    for(size_t i=0;i<OUT_UNITS;i++)if(change->range[i].active)next.range[i]=change->range[i];
    next.handled|=change->handled&&(!change->reset||contract_predicates(change));next.english=change->english;
    next.json|=change->json;next.quoted|=change->quoted;next.no_comma|=change->no_comma;if(change->bullets&&!change->numbered){
        if(next.numbered&&next.range[OUT_NUMBERED].active&&!change->range[OUT_BULLETS].active)next.range[OUT_BULLETS]=next.range[OUT_NUMBERED];
        next.numbered=false;next.range[OUT_NUMBERED]=(OutRange){0};
    }
    if(change->numbered&&!change->bullets){
        if(next.bullets&&next.range[OUT_BULLETS].active&&!change->range[OUT_NUMBERED].active)next.range[OUT_NUMBERED]=next.range[OUT_BULLETS];
        next.bullets=false;next.range[OUT_BULLETS]=(OutRange){0};
    }
    next.bullets|=change->bullets;next.numbered|=change->numbered;
    if(change->uppercase||change->lowercase){next.uppercase=change->uppercase;next.lowercase=change->lowercase;}
    next.contradictory|=change->contradictory;next.unparsed_constraint|=change->unparsed_constraint;
#define REPLACE(field) if(change->field&&!chat_text(&next.field,change->field))goto fail
    REPLACE(prefix);REPLACE(suffix);
    for(size_t i=0;i<change->rule_count;i++)if(!rule_insert(&next,&change->rules[i],true))goto fail;
#undef REPLACE
    adopted:
    free(next.request);next.request=NULL;next.owner=0;next.reset=next.additive=next.deictic=next.status_owner=false;contract_free(c);*c=next;return true;
fail:contract_free(&next);return false;
}
bool contract_remove(OutContract*c,const OutContract*axes){
    OutContract next={0};if(!contract_clone(c,&next))return false;
    for(size_t j=0;j<OUT_UNITS;j++)if(axes->range[j].active)next.range[j]=(OutRange){0};
    if(axes->json)next.json=false;
    if(axes->quoted)next.quoted=false;
    if(axes->no_comma)next.no_comma=false;
    if(axes->bullets){next.bullets=false;next.range[OUT_BULLETS]=(OutRange){0};}
    if(axes->numbered){next.numbered=false;next.range[OUT_NUMBERED]=(OutRange){0};}
    if(axes->uppercase)next.uppercase=false;
    if(axes->lowercase)next.lowercase=false;
    if(axes->prefix&&next.prefix&&(!*axes->prefix||!strcmp(axes->prefix,next.prefix))){free(next.prefix);next.prefix=NULL;}
    if(axes->suffix&&next.suffix&&(!*axes->suffix||!strcmp(axes->suffix,next.suffix))){free(next.suffix);next.suffix=NULL;}
    for(size_t j=0;j<next.rule_count;){
        bool remove=false;for(size_t k=0;k<axes->rule_count;k++)if(rule_same(&next.rules[j],&axes->rules[k]))remove=true;
        if(remove){free(next.rules[j].literal);memmove(&next.rules[j],&next.rules[j+1],(next.rule_count-j-1)*sizeof(next.rules[0]));next.rule_count--;next.rules[next.rule_count]=(OutRule){0};}
        else j++;
    }
    /* A previously admitted state is consistent; removing predicates
       cannot add an incompatibility. Its remaining active axes are the
       only source of the handled bit. */
    next.handled=contract_predicates(&next);next.english=axes->english;
    contract_free(c);*c=next;return true;
}
static bool range_add(OutContract *c,int unit,size_t lo,size_t hi){
    if(unit<0||unit>=OUT_UNITS)return false;
    OutRange *r=&c->range[unit];
    if(!r->active)*r=(OutRange){lo,hi,true};
    else{if(lo>r->min)r->min=lo;if(hi<r->max)r->max=hi;}
    c->contradictory|=r->min>r->max;c->handled=true;return true;
}
static bool quantity(const char **s,size_t *v){
    size_t used=0,value=0;
    if(!md_cardinal_prefix(*s,MD_CARD_EN,100000u,&value,&used))return false;
    *s+=used;*v=value;return true;
}
static const char *strip_lead(const char *s){
    const char *const leads[]={"your response must contain ","your response should contain ","your answer must contain ","the response must contain ","the response should contain ","the answer should contain ","your response must be ","your response should be ","the response must be ","the response should be ","your answer should be ","your answer must be ","please ", "respond in ","answer in ","answer with ","respond with ","write in ","write ","use ","contain ","include ","consist of ","have ","be ","keep it to ","make it ","in "};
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
    static const char *const eng[]={"numbered list items","numbered list item","numbered items","numbered item","uppercase words","uppercase word","lowercase words","lowercase word","bulleted list items","bulleted list item","bullet list items","bullet list item","bullet points","bullet point","list items","list item","sentences","sentence","paragraphs","paragraph","characters","character","bullets","bullet","lines","line","letters","letter","digits","digit","words","word"};
    static const int units[]={OUT_NUMBERED,OUT_NUMBERED,OUT_NUMBERED,OUT_NUMBERED,OUT_UPPER_WORDS,OUT_UPPER_WORDS,OUT_LOWER_WORDS,OUT_LOWER_WORDS,OUT_BULLETS,OUT_BULLETS,OUT_BULLETS,OUT_BULLETS,OUT_BULLETS,OUT_BULLETS,OUT_ITEMS,OUT_ITEMS,OUT_SENTENCES,OUT_SENTENCES,OUT_PARAGRAPHS,OUT_PARAGRAPHS,OUT_CHARACTERS,OUT_CHARACTERS,OUT_BULLETS,OUT_BULLETS,OUT_LINES,OUT_LINES,OUT_LETTERS,OUT_LETTERS,OUT_DIGITS,OUT_DIGITS,OUT_WORDS,OUT_WORDS};
    int u=-1;for(size_t i=0;i<sizeof(eng)/sizeof(*eng);i++)if(at(s,eng[i])&&!isalnum((unsigned char)s[strlen(eng[i])])){u=units[i];s+=strlen(eng[i]);break;}
    if(u<0){
        static const char *const j[]={"段落","文字","箇条書き","項目","文","語","行"};
        static const int ju[]={OUT_PARAGRAPHS,OUT_CHARACTERS,OUT_BULLETS,OUT_BULLETS,OUT_SENTENCES,OUT_WORDS,OUT_LINES};
        for(size_t i=0;i<sizeof(j)/sizeof(*j);i++)if(at(s,j[i])){u=ju[i];s+=strlen(j[i]);ja=true;break;}
    }
    if(u<0)return false;
    if(ja){if(at(s,"以内")||at(s,"以下")){mode=3;s+=6;}else if(at(s,"以上")){mode=2;s+=6;}
        const char *const tails[]={"で答えて","で回答して","で書いて","で","にして","にする","とする",""};
        bool ok=false;for(size_t i=0;i<7;i++)if(chat_equal(s,tails[i]))ok=true;if(!ok)return false;
    }else{
        const char *const tails[]={""," in total"," long"," in your response"," in the response"," in your answer"," in the answer"," in the entire response"," in total in your response"," in total in the response"," in your entire response"," in your entire answer"," overall"," altogether"};
        bool ok=false;for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++)if(chat_equal(s,tails[i]))ok=true;if(!ok)return false;
    }
    if(mode==0||mode==1)min=max=n;
    else if(mode==2||mode==5)min=n;
    else if(mode==3||mode==4)max=n;
    else if(mode==6||mode==8){if(!n){c->contradictory=true;c->handled=true;return true;}max=n-1;}
    else if(mode==7)min=n+1;
    else if(mode==9){min=n;max=upper;}
    if(u==OUT_BULLETS&&min)c->bullets=true;
    if(u==OUT_NUMBERED&&min)c->numbered=true;
    return range_add(c,u,min,max);
}
static bool literal(OutContract *c,char **slot,const char *s){
    /* Require an explicit quoted literal so semantic prose is never
       silently removed as a formatting phrase. */
    const char *close=NULL;size_t z=0;
    if(at(s,"\"")){close="\"";z=1;}else if(at(s,"“")){close="”";z=3;}else if(at(s,"「")){close="」";z=3;}else if(at(s,"『")){close="』";z=3;}else if(at(s,"‘")){close="’";z=3;}else if(at(s,"«")){close="»";z=2;}else if(at(s,"'")){close="'";z=1;}
    if(!close)return false;
    size_t n=strlen(s);if(n<=z+strlen(close)||!end(s,close))return false;
    char *v=chat_slice(s+z,n-z-strlen(close));if(!v)return false;if(strstr(v,close)){free(v);return false;}
    if(*slot){if(strcmp(*slot,v))c->contradictory=true;free(v);}
    else *slot=v;
    c->handled=true;return true;
}
/* Separate lexical match and count intent. A quoted span can be a word,
 * phrase, character or exact substring, with independent cardinality. */
static bool extract_literal(const char *s,char **value,const char **tail){
    *value=NULL;*tail=NULL;const char *close=NULL;
    if(at(s,"\""))close="\"";else if(at(s,"“"))close="”";else if(at(s,"「"))close="」";else if(at(s,"『"))close="』";else if(at(s,"‘"))close="’";else if(at(s,"«"))close="»";else if(at(s,"'"))close="'";
    if(!close)return false;
    size_t start=at(s,"“")||at(s,"「")||at(s,"『")||at(s,"‘")?3:at(s,"«")?2:1;const char *z=s+start;
    while(*z&&!at(z,close))z++;
    if(!*z||z==s+start)return false;
    *value=chat_slice(s+start,(size_t)(z-s-start));if(!*value)return false;
    *tail=z+strlen(close);while(**tail==' ')(*tail)++;return true;
}
static bool repetitions(const char *raw,OutRange *r){
    const char *s=raw;while(*s==' ')s++;
    if(!*s){*r=(OutRange){1,SIZE_MAX,true};return true;}
    if(chat_equal(s,"once")){*r=(OutRange){1,1,true};return true;}
    if(chat_equal(s,"twice")){*r=(OutRange){2,2,true};return true;}
    const char *const ops[]={"exactly ","at least ","at most ","no more than ","no less than ","fewer than ","more than ","between ","less than "};
    int mode=0;for(size_t i=0;i<sizeof(ops)/sizeof(*ops);i++)if(at(s,ops[i])){mode=(int)i+1;s+=strlen(ops[i]);break;}
    size_t n=0,m=0;
    if(chat_equal(s,"once")||chat_equal(s,"twice")){
        n=chat_equal(s,"once")?1u:2u;
        if(mode==8)return false;
        *r=(OutRange){n,n,true};
        if(mode==2||mode==5)r->max=SIZE_MAX;else if(mode==3||mode==4)r->min=0;else if(mode==6||mode==7){if(mode==6){r->min=0;r->max=n-1;}else{r->min=n+1;r->max=SIZE_MAX;}}
        return true;
    }
    if(!quantity(&s,&n))return false;
    if(mode==8){if(!at(s," and "))return false;s+=5;if(!quantity(&s,&m))return false;}
    if(!chat_equal(s," time")&&!chat_equal(s," times")&&!chat_equal(s," occurrence")&&!chat_equal(s," occurrences"))return false;
    *r=(OutRange){n,n,true};
    if(mode==2||mode==5)r->max=SIZE_MAX;else if(mode==3||mode==4)r->min=0;
    else if(mode==6){r->min=0;r->max=n?n-1:0;if(!n)r->min=1;}
    else if(mode==7){r->min=n+1;r->max=SIZE_MAX;}else if(mode==8)r->max=m;else if(mode==9){r->min=n?0:1;r->max=n?n-1:0;}
    return true;
}
/* A named lexical operand is distinct from arbitrary unquoted prose.
 * A single explicitly typed word may be unquoted; multiword literals
 * and lists retain their quotation boundary and cardinality. */
static bool lexical_operand(const char *a,bool typed,char **value,const char **tail){
    if(extract_literal(a,value,tail))return true;
    *value=NULL;*tail=NULL;if(!typed)return false;
    const char *z=a;while(*z&&(isalnum((unsigned char)*z)||(unsigned char)*z>=128||*z=='-'||*z=='_'||*z=='\''))z++;
    if(z==a)return false;
    *value=chat_slice(a,(size_t)(z-a));if(!*value)return false;
    while(*z==' ')z++;
    *tail=z;return true;
}
static bool parse_lexical(OutContract *c,const char *s,OutScope scope){
    const char *a=s;bool neg=false,passive=false,typed=false,multiple=false;OutMeasure measure=OM_TEXT;
    const char *const negative[]={"do not use ","do not include ","never use ","avoid ","must not contain ","must not include ","must not use ","without using "};
    const char *const positive[]={"include ","includes ","including ","contain ","contains ","containing ","use ","using ","with ","must contain ","must include ","must use ","should contain ","should include ","should use "};
    bool head=false,with=false;
    for(size_t i=0;i<sizeof(negative)/sizeof(*negative);i++)if(at(a,negative[i])){a+=strlen(negative[i]);neg=head=true;break;}
    if(!head)for(size_t i=0;i<sizeof(positive)/sizeof(*positive);i++)if(at(a,positive[i])){with=at(a,"with ");a+=strlen(positive[i]);head=true;break;}
    if(!head&&at(a,"start with ")){a+=11;measure=OM_PREFIX;head=true;}
    if(!head&&at(a,"begin with ")){a+=11;measure=OM_PREFIX;head=true;}
    if(!head&&at(a,"end with ")){a+=9;measure=OM_SUFFIX;head=true;}
    if(at(a,"the "))a+=4;
    const struct {const char *s;OutMeasure m;bool plural;} types[]={
        {"words ",OM_WORD,true},{"phrases ",OM_WORD,true},{"letters ",OM_CHAR,true},{"characters ",OM_CHAR,true},{"substrings ",OM_TEXT,true},
        {"word ",OM_WORD,false},{"phrase ",OM_WORD,false},{"letter ",OM_CHAR,false},{"character ",OM_CHAR,false},{"substring ",OM_TEXT,false},{"text ",OM_TEXT,false},{"punctuation mark ",OM_CHAR,false}};
    if(measure==OM_TEXT)for(size_t i=0;i<sizeof(types)/sizeof(*types);i++)if(at(a,types[i].s)){a+=strlen(types[i].s);measure=types[i].m;typed=true;multiple=types[i].plural;if(!head)passive=true;break;}
    if((!head&&!passive)||(with&&!typed))return false;
    char *values[OUT_RULE_MAX]={0};size_t n=0;const char *tail=NULL;bool ok=true;
    do{
        if(n==OUT_RULE_MAX||!lexical_operand(a,typed&&measure!=OM_TEXT,&values[n],&tail)){ok=false;break;}
        if(measure==OM_CHAR){size_t chars=0;for(const unsigned char *p=(unsigned char*)values[n];*p;p++)if((*p&0xc0)!=0x80)chars++;if(chars!=1){free(values[n]);values[n]=NULL;ok=false;break;}}
        n++;
        if(!multiple)break;
        if(at(tail,", ")){a=tail+2;if(at(a,"and "))a+=4;}
        else if(at(tail,"and "))a=tail+4;
        else break;
        while(*a==' ')a++;
    }while(true);
    if(ok&&multiple&&n<2)ok=false;
    if(ok&&passive){
        const char *const forms[]={"must appear ","should appear ","appears ","must occur ","should occur ","occurs ","must each appear ","should each appear "};
        bool found=false;for(size_t i=0;i<sizeof(forms)/sizeof(*forms);i++)if(at(tail,forms[i])){tail+=strlen(forms[i]);found=true;break;}
        if(!found)ok=false;
    }
    if(ok&&multiple&&at(tail,"each "))tail+=5;
    OutRange r={0};
    if(ok){
        if(neg){ok=!*tail;r=(OutRange){0,0,true};}
        else if(measure==OM_PREFIX||measure==OM_SUFFIX){ok=!*tail;r=(OutRange){1,1,true};}
        else ok=repetitions(tail,&r);
    }
    for(size_t j=0;j<n&&ok;j++){OutRule rule={scope,measure,0,values[j],r};ok=rule_insert(c,&rule,false);}
    for(size_t j=0;j<n;j++)free(values[j]);
    return ok;
}
static bool parse_scoped(OutContract *c,const char *s){
    if(at(s,"in each "))s+=8;else if(at(s,"in every "))s+=9;else if(at(s,"each "))s+=5;else if(at(s,"every "))s+=6;else return false;
    const struct {const char *s;OutScope scope;} scopes[]={{"sentence ",OS_SENTENCE},{"paragraph ",OS_PARAGRAPH},{"line ",OS_LINE},{"list item ",OS_ITEM},{"bullet point ",OS_ITEM},{"item ",OS_ITEM}};
    OutScope scope=OS_ALL;
    for(size_t i=0;i<sizeof(scopes)/sizeof(*scopes);i++)if(at(s,scopes[i].s)){s+=strlen(scopes[i].s);scope=scopes[i].scope;break;}
    if(scope==OS_ALL)return false;
    const char *const modals[]={"must ","should ","shall "};for(size_t i=0;i<sizeof(modals)/sizeof(*modals);i++)if(at(s,modals[i])){s+=strlen(modals[i]);break;}
    if(parse_lexical(c,s,scope))return true;
    const char *const verbs[]={"contain ","contains ","have ","has ","be ","is ","consist of ","consists of "};
    for(size_t i=0;i<sizeof(verbs)/sizeof(*verbs);i++)if(at(s,verbs[i])){s+=strlen(verbs[i]);break;}
    OutContract temp={0};bool ok=parse_count(&temp,s);
    if(ok){bool found=false;for(int i=0;i<OUT_UNITS;i++)if(temp.range[i].active){OutRule rule={scope,OM_UNIT,i,NULL,temp.range[i]};ok=ok&&rule_insert(c,&rule,false);found=true;}ok=ok&&found;}
    contract_free(&temp);return ok;
}
/* Tail-scoped predicates share the same parser as subject-scoped ones.
   Only a complete predicate preceding the terminal scope is adopted. */
static bool parse_scope_tail(OutContract *c,const char *s){
    static const struct {const char *name;OutScope scope;} scopes[]={
        {"sentence",OS_SENTENCE},{"paragraph",OS_PARAGRAPH},{"line",OS_LINE},{"list item",OS_ITEM},{"bullet point",OS_ITEM},{"item",OS_ITEM}};
    const char *const quantifiers[]={" in each "," in every "};
    size_t len=strlen(s);
    for(size_t i=0;i<sizeof scopes/sizeof *scopes;i++)for(size_t q=0;q<2;q++){
        size_t zn=strlen(scopes[i].name),zq=strlen(quantifiers[q]),z=zn+zq;
        if(len<=z||!at(s+len-z,quantifiers[q])||!chat_equal(s+len-zn,scopes[i].name))continue;
        char *head=chat_slice(s,len-z);if(!head)return false;
        OutContract tmp={0};bool ok=parse_lexical(&tmp,head,scopes[i].scope)||parse_count(&tmp,head);
        free(head);
        if(ok){
            for(size_t j=0;j<tmp.rule_count&&ok;j++)ok=rule_insert(c,&tmp.rules[j],false);
            for(int j=0;j<OUT_UNITS&&ok;j++)if(tmp.range[j].active){
                OutRule r={scopes[i].scope,OM_UNIT,j,NULL,tmp.range[j]};ok=rule_insert(c,&r,false);
            }
        }
        contract_free(&tmp);return ok;
    }
    return false;
}
/* Formatting intent is independent of the subject and content generator. */
static bool parse_case(OutContract *c,const char *raw){
    const char *a=strip_lead(raw);
    const char *const leads[]={"be in ","be entirely in ","be written in ","be all ","be ","in ","entirely in ","all in ","written in ","write your response in ","write your answer in ","write the entire response in ","make your response ","make your answer "};
    for(size_t i=0;i<sizeof(leads)/sizeof(*leads);i++)if(at(a,leads[i])){a+=strlen(leads[i]);break;}
    const char *const up[]={"uppercase","upper case","all caps","all capital letters","capital letters","uppercase letters","all uppercase","all uppercase letters","english capital letters","英字をすべて大文字","英字はすべて大文字","英字を大文字で"};
    const char *const low[]={"lowercase","lower case","all lowercase","all lowercase letters","lowercase letters","small letters","english lowercase letters","英字をすべて小文字","英字はすべて小文字","英字を小文字で"};
    bool matched=false;
    for(size_t i=0;i<sizeof(up)/sizeof(*up);i++)if(chat_equal(a,up[i])){c->uppercase=true;matched=true;break;}
    for(size_t i=0;i<sizeof(low)/sizeof(*low);i++)if(chat_equal(a,low[i])){c->lowercase=true;matched=true;break;}
    if(matched){c->handled=true;c->contradictory|=c->uppercase&&c->lowercase;}
    return matched;
}
/* Complete typed declarative and imperative forms. All literal values
 * are supplied by the current user; explanatory examples are syntax,
 * not content to reproduce. */
/* Response-scoped controls are compositional. Match the owner and
 * operation separately; literal payloads remain in their original bytes.
 * A complete quoted literal or explicit exact-phrase delimiter is required
 * for a response boundary, never an arbitrary trailing topic phrase. */
static bool response_boundary(OutContract*c,const char*raw){
    static const struct {const char*lead;bool prefix;} heads[]={
        {"finish your response with ",false},{"finish your answer with ",false},{"end your response with ",false},{"end your answer with ",false},{"your response must end with ",false},{"your answer must end with ",false},{"the response should end with ",false},{"the answer should end with ",false},
        {"begin your response with ",true},{"begin your answer with ",true},{"start your response with ",true},{"start your answer with ",true},{"your response must begin with ",true},{"your answer must start with ",true},
        {"terminez votre réponse par ",false},{"termine ta réponse par ",false},{"finissez votre réponse par ",false},{"concluez votre réponse par ",false},{"votre réponse doit se terminer par ",false},{"la réponse doit se terminer par ",false},
        {"commencez votre réponse par ",true},{"commence ta réponse par ",true},{"votre réponse doit commencer par ",true},
        {"termina tu respuesta con ",false},{"termine su respuesta con ",false},{"finaliza tu respuesta con ",false},{"concluye tu respuesta con ",false},{"finalice su respuesta con ",false},{"tu respuesta debe finalizar con ",false},{"tu respuesta debe terminar con ",false},{"la respuesta debe terminar con ",false},
        {"comienza tu respuesta con ",true},{"tu respuesta debe comenzar con ",true},
        {"termina la tua risposta con ",false},{"concludi la tua risposta con ",false},{"concludi la risposta con ",false},{"la tua risposta deve concludersi con ",false},{"la tua risposta deve terminare con ",false},{"la risposta deve finire con ",false},
        {"inizia la tua risposta con ",true},{"la tua risposta deve iniziare con ",true},
        {"termine sua resposta com ",false},{"finalize sua resposta com ",false},{"conclua sua resposta com ",false},{"a resposta deve finalizar com ",false},{"a sua resposta deve terminar com ",false},{"sua resposta deve terminar com ",false},{"a resposta deve terminar com ",false},
        {"comece sua resposta com ",true},{"sua resposta deve começar com ",true},
        {"закончите свой ответ ",false},{"завершите свой ответ ",false},{"завершите ответ ",false},{"закончите ответ ",false},{"закончите свой ответ словами ",false},{"ваш ответ должен завершаться ",false},{"ваш ответ должен заканчиваться ",false},{"ответ должен заканчиваться ",false},
        {"начните свой ответ ",true},{"ваш ответ должен начинаться ",true},
        {"请用以下短语结束回答",false},{"用以下短语结束你的回答",false},{"回答必须以以下短语结尾",false},
        {"अपना उत्तर इस वाक्यांश से समाप्त करें",false},{"अपने उत्तर को इस वाक्यांश के साथ समाप्त करें",false},{"उत्तर का अंत इस वाक्यांश से करें",false}
    };
    static const char*const exact[]={"this exact phrase","the exact phrase","the following phrase","this phrase","the following words","the exact words","the phrase","the words","the word","cette phrase exacte","la phrase exacte","la phrase suivante","les mots exacts","les mots suivants","cette expression exacte","l’expression suivante","cette phrase","esta frase exacta","la frase exacta","la siguiente frase","las siguientes palabras","estas palabras exactas","esta frase","questa frase esatta","la frase esatta","la seguente frase","le seguenti parole","queste parole esatte","questa frase","esta frase exata","a frase exata","a seguinte frase","as seguintes palavras","estas palavras exatas","esta frase","следующей точной фразой","этой точной фразой","следующей фразой","точной фразой","этой фразой","следующими словами","以下短语","以下文字"};
    char*fold=chat_uc_map(raw,strlen(raw),UC_TO_FOLD);if(!fold)return false;
    /* The byte offset of a folded prefix is valid only if its original
       prefix folds to the same string with the same byte length. */
    bool ok=false;
    for(size_t i=0;i<sizeof heads/sizeof *heads&&!ok;i++){
        size_t width=strlen(heads[i].lead);if(!at(fold,heads[i].lead)||strlen(raw)<width)continue;
        char *origprefix=chat_uc_map(raw,width,UC_TO_FOLD);bool same=origprefix&&!strcmp(origprefix,heads[i].lead);free(origprefix);if(!same)continue;
        const char*a=raw+width,*f=fold+width;bool delimited=false;
        while(isspace((unsigned char)*a)&&isspace((unsigned char)*f)){a++;f++;}
        for(size_t j=0;j<sizeof exact/sizeof *exact;j++)if(at(f,exact[j])){
            size_t n=strlen(exact[j]);if(strlen(a)<n)continue;
            char *orig=chat_uc_map(a,n,UC_TO_FOLD);bool equal=orig&&!strcmp(orig,exact[j]);free(orig);if(!equal)continue;
            if(f[n]&&f[n]!=' '&&f[n]!=':'&&!at(f+n,"："))continue;
            a+=n;f+=n;delimited=true;break;
        }
        while(isspace((unsigned char)*a))a++;
        if(*a==':'||at(a,"：")){a+=*a==':'?1:3;delimited=true;}
        while(isspace((unsigned char)*a))a++;
        char *value=NULL;const char*tail=NULL;
        if(extract_literal(a,&value,&tail)){
            while(isspace((unsigned char)*tail))tail++;
            if(*tail){free(value);continue;}
        }else if(delimited)value=chat_trim(a);
        if(!value||!*value||strlen(value)>512){free(value);continue;}
        char **slot=heads[i].prefix?&c->prefix:&c->suffix;
        if(*slot&&strcmp(*slot,value))c->contradictory=true;
        else if(!*slot){if(!chat_text(slot,value)){free(value);break;}}
        c->handled=true;ok=true;free(value);
    }
    free(fold);return ok;
}
/* Explicit horizontal-rule paragraph layout. The marker is a
 * user-supplied literal, not part of the paragraph content. */
static const char *divider_clause(const char *a, char marker[4]){
    const char *const heads[]={
        "paragraphs are separated with ", "paragraphs are separated by ",
        "paragraphs must be separated with ", "paragraphs must be separated by ",
        "separate paragraphs with ", "separate each paragraph with ",
        "separate the paragraphs with "};
    for(size_t j=0;j<sizeof heads/sizeof *heads;j++)if(at(a,heads[j])){
        const char *p=a+strlen(heads[j]);if(at(p,"the "))p+=4;if(at(p,"a "))p+=2;
        const char *const kinds[]={"markdown divider","markdown horizontal rule","horizontal rule","divider"};
        for(size_t k=0;k<sizeof kinds/sizeof *kinds;k++)if(at(p,kinds[k])){
            const char *v=p+strlen(kinds[k]);if(*v==':')v++;
            while(*v==' '||*v=='\t')v++;
            char quote=(*v=='`'||*v=='"'||*v==39)?*v++:0;
            if(!at(v,"***")&&!at(v,"---")&&!at(v,"___"))continue;
            memcpy(marker,v,3);marker[3]=0;v+=3;
            if(quote){if(*v!=quote)continue;v++;}
            if(*v=='.')v++;
            if(*v&&!isspace((unsigned char)*v))continue;
            return v;
        }
    }
    return NULL;
}
/* An ordinal paragraph reference implies the paragraph exists.
   Interpret both number-first and unit-first syntax without prescribing
   how many other paragraphs the author should generate. */
static bool paragraph_index(const char **cursor,size_t *index){
    const char*p=*cursor;*index=0;
    if(at(p,"the "))p+=4;
    if(at(p,"paragraph ")){p+=10;if(!quantity(&p,index))return false;}
    else{
        static const char *const ordinal[]={"first","second","third","fourth","fifth","sixth","seventh","eighth","ninth","tenth"};
        for(size_t j=0;j<sizeof ordinal/sizeof *ordinal;j++)if(at(p,ordinal[j])&&p[strlen(ordinal[j])]==' '){*index=j+1;p+=strlen(ordinal[j]);break;}
        if(!*index){if(!quantity(&p,index))return false;
            const char *suffix=*index%100>=11&&*index%100<=13?"th":*index%10==1?"st":*index%10==2?"nd":*index%10==3?"rd":"th";
            if(!at(p,suffix))return false;
            p+=2;
        }
        if(!at(p," paragraph"))return false;
        p+=10;
    }
    if(!*index||*index>64)return false;
    *cursor=p;return true;
}
static bool paragraph_start_rule(OutContract *c,const char *raw){
    const char*p=raw;size_t index=0;bool first_word=false;
    if(at(p,"make sure that "))p+=15;
    else if(at(p,"ensure that "))p+=12;
    else if(at(p,"make sure "))p+=10;
    if(at(p,"the first word of ")){p+=18;first_word=true;}
    else if(at(p,"the first word in ")){p+=18;first_word=true;}
    else if(at(p,"first word of ")){p+=14;first_word=true;}
    if(!paragraph_index(&p,&index))return false;
    if(at(p," must "))p+=6;else if(at(p," should "))p+=8;else if(at(p," shall "))p+=7;
    else if(first_word&&at(p," is "))p+=1;else return false;
    if(first_word){if(at(p,"be "))p+=3;else if(at(p,"is "))p+=3;else return false;}
    else if(at(p,"start with "))p+=11;else if(at(p,"begin with "))p+=11;else return false;
    if(at(p,"the "))p+=4;
    if(at(p,"word "))p+=5;
    char *word=NULL;const char *tail=NULL;
    if(!lexical_operand(p,true,&word,&tail))return false;
    OutRule rule={OS_ALL,OM_PARA_START,(int)index,word,{1,1,true}};
    bool ok=!*tail&&rule_insert(c,&rule,false)&&range_add(c,OUT_PARAGRAPHS,index,SIZE_MAX);
    free(word);return ok;
}
static bool rich_format(OutContract *c,const char *a){
    char divider[4];const char *divider_end=divider_clause(a,divider);
    if(divider_end&&!*divider_end){
        OutRule r={OS_ALL,OM_PARA_DIVIDER,0,divider,{1,1,true}};
        return rule_insert(c,&r,false);
    }
    if(chat_equal(a,"entire output should be wrapped in JSON format")||chat_equal(a,"entire output should be wrapped in JSON format. You can use markdown ticks such as ```")){
        c->json=c->handled=true;return true;
    }
    if(chat_equal(a,"You can use markdown ticks such as ```"))return c->json;
    if((at(a,"your answer must contain a title")||at(a,"your response must contain a title")||at(a,"include a title")||at(a,"add a title")||at(a,"give the answer a title"))&&
       (end(a,"double angular brackets")||end(a,"double angle brackets")||(find(a,"<<")&&end(a,">>")))){
        return range_add(c,OUT_TITLES,1,SIZE_MAX);
    }
    const char *p=a;size_t n=0;
    if(at(p,"there should be ")){
        p+=strlen("there should be ");
        if(quantity(&p,&n)&&chat_equal(p," paragraphs"))return range_add(c,OUT_PARAGRAPHS,n,n);
    }
    if(chat_equal(a,"Paragraphs and only paragraphs are separated with each other by two new lines as if it was '\\n\\n' in python"))return true;
    if(paragraph_start_rule(c,a))return true;
    p=a;
    const char *const ps[]={"at the end of your response, please explicitly add a postscript starting with ","add a postscript starting with ","include a postscript starting with "};
    for(size_t i=0;i<sizeof ps/sizeof *ps;i++)if(at(p,ps[i])){
        const char *v=p+strlen(ps[i]);char *marker=NULL;const char *tail=NULL;
        if(!extract_literal(v,&marker,&tail)){
            if(!*v||strlen(v)>32||strchr(v,' ')||strchr(v,'\n'))return false;
            marker=chat_dup(v);tail=v+strlen(v);
        }
        if(!marker)return false;
        OutRule rule={OS_ALL,OM_POSTSCRIPT,0,marker,{1,1,true}};
        bool ok=!*tail&&rule_insert(c,&rule,false);free(marker);return ok;
    }
    p=a;
    if(at(p,"highlight at least ")){
        p+=strlen("highlight at least ");if(quantity(&p,&n)&&(at(p," sections")||at(p," section"))&&find(p,"markdown")&&(end(p,"markdown")||end(p,"*")))return range_add(c,OUT_HIGHLIGHTS,n,SIZE_MAX);
    }
    p=a;
    if(at(p,"the response must contain at least "))p+=strlen("the response must contain at least ");
    else if(at(p,"your response must contain at least "))p+=strlen("your response must contain at least ");
    else p=NULL;
    if(p&&quantity(&p,&n)&&at(p," placeholders")&&find(p,"square brackets")&&(end(p,"square brackets")||end(p,"]")))return range_add(c,OUT_PLACEHOLDERS,n,SIZE_MAX);
    const char *const finish[]={"finish your response with this exact phrase ","finish your answer with this exact phrase ","end your response with the exact phrase ","end your answer with the exact phrase "};
    for(size_t i=0;i<sizeof finish/sizeof *finish;i++)if(at(a,finish[i])){
        const char *v=a+strlen(finish[i]);const char *endp=find(v,". no other words should follow this phrase");
        if(endp&&!chat_equal(endp,". no other words should follow this phrase"))return false;
        char *value=endp?chat_slice(v,(size_t)(endp-v)):chat_trim(v);if(!value||!*value){free(value);return false;}
        bool ok=literal(c,&c->suffix,value);
        if(!ok){if(c->suffix&&strcmp(c->suffix,value))c->contradictory=true;else if(!c->suffix)ok=chat_text(&c->suffix,value);else ok=true;c->handled=true;}
        free(value);return ok;
    }
    p=a;bool neg=false;
    if(at(p,"do not include keywords ")){neg=true;p+=strlen("do not include keywords ");}
    else if(at(p,"include keywords "))p+=strlen("include keywords ");
    else p=NULL;
    if(p&&*p=='['){
        p++;char *values[OUT_RULE_MAX]={0};size_t count=0;bool ok=true;
        for(;;){while(isspace((unsigned char)*p))p++;const char *tail=NULL;
            if(count==OUT_RULE_MAX||!extract_literal(p,&values[count],&tail)){ok=false;break;}
            count++;p=tail;if(*p==']'){p++;break;}if(*p!=','){ok=false;break;}p++;
        }
        if(ok)ok=chat_equal(p," in the response")||chat_equal(p," in your response")||chat_equal(p," in the answer")||!*p;
        for(size_t j=0;j<count&&ok;j++){OutRule r={OS_ALL,OM_WORD,0,values[j],{neg?0:1,neg?0:SIZE_MAX,true}};ok=rule_insert(c,&r,false);}
        for(size_t j=0;j<count;j++)free(values[j]);
        return ok&&count;
    }
    if(at(a,"in your response, the word ")||at(a,"in your answer, the word ")){
        p=a+(at(a,"in your response,")?strlen("in your response, the "):strlen("in your answer, the "));
        return parse_lexical(c,p,OS_ALL);
    }
    return response_boundary(c,a);
}
/* Language-specific surface grammar maps only complete, explicit
 * formatting directives to the same language-neutral predicates.
 * The content is never translated or inferred by this table. */
/* An output-envelope request is composed from a response owner, a
 * grammatical control operator and a wrapping operation, independently
 * of the subject matter. Locale lexemes are input adapters to the same
 * predicate, not separate realization paths or complete request strings. */
static bool control_lexeme(const char*s,const char*alternatives,bool leading){
    for(const char*p=alternatives;*p;){
        const char*z=strchr(p,'|');size_t n=z?(size_t)(z-p):strlen(p);
        if(n&&n<128){
            char term[128];memcpy(term,p,n);term[n]=0;
            if(leading?at(s,term):find(s,term)!=NULL)return true;
        }
        if(!z)break;
        p=z+1;
    }
    return false;
}
static bool quotation_control_folded(OutContract*c,const char*s){
    /* A separate quote-bearing source, an explanation about quotes or
       an instruction with a conditional/negative scope is not a request
       to serialize the entire output. */
    if(strlen(s)>320||strpbrk(s,"\"?:;!\r\n")||find(s,"“")||find(s,"”")||find(s,"？")||find(s,"："))return false;
    static const char *const polite[]={"please ","veuillez ","por favor ","per favore ","пожалуйста ","пожалуйста, ","请","請","कृपया "};
    for(size_t j=0;j<sizeof polite/sizeof *polite;j++)if(at(s,polite[j])){s+=strlen(polite[j]);break;}
        typedef struct {const char*imperative,*declarative,*modal,*owner,*wrapper,*quotes,*excluded;} QuoteGrammar;
    static const QuoteGrammar rules[]={
        {"wrap |enclose |put |surround |place ","your |the |this |all of |entire |whole "," must | should | shall | needs to | has to ","response|answer|output|result|text","wrap|enclos|surround|put |place ","double quotes|double quotation marks"," not | without | if | unless | because | why | example | single quotes"},
        {"entour|encadr|mettez |mets |placez |enveloppez ","votre |ta |la |l'ensemble |le "," doit | devrait | faut ","réponse|texte|résultat|sortie","entour|encadr|mett|plac|envelopp","guillemets doubles|doubles guillemets"," pas | sans | si | parce que | exemple"},
        {"envuelv|encierra|encierre|pon |ponga |coloca|coloque ","tu |su |la |toda |todo |el "," debe | debería | deberá | tiene que ","respuesta|texto|resultado|salida","envuelv|envolv|encerr|encierra|pon |ponga|coloc|coloqu","comillas dobles|dobles comillas"," no | sin | si | porque | ejemplo"},
        {"racchiud|racchiudi |avvolg|metti |metta |includi ","la |l'intera |tutta |il |la tua "," deve | dovrebbe | dovrà ","risposta|testo|risultato|output","racchiud|racchius|avvolg|avvolt|mett|includ","virgolette doppie|doppie virgolette"," non | senza | se | perché | esempio"},
        {"coloque |ponha |envolva |enquadre |cerque ","sua |a |toda |todo |o "," deve | deverá | deveria | precisa ","resposta|texto|resultado|saída","coloc|ponha|envolv|enquadr|cerqu","aspas duplas|duplas aspas"," não | sem | se | porque | exemplo"},
        {"заключ|оберн|помест|возьм|окруж","ваш |весь |вся |ответ |всю |полный |результат "," должен | должна | должно | следует | необходимо ","ответ|текст|результат","заключ|оберн|обёрн|помест|возьм|взят|окруж","двойные кавычки|двойных кавычек|двойными кавычками"," не | без | если | потому что | пример"},
        {"将|將|用|把","整个|整個|你的|您的|回答|回复|回覆|答案|输出|輸出","必须|必須|应该|應該|需要|应当|應當|要","回答|回复|回覆|答案|输出|輸出|响应|響應","括|包裹|围|圍|封闭|封閉","双引号|雙引號","不要|不得|不应|不應|无需|無需|不必|禁止|例如|如果"},
        {"अपने|अपना|पूरे|पूरा","उत्तर|प्रतिक्रिया|जवाब|आपका|आपके","चाहिए|ज़रूरी|आवश्यक|अनिवार्य","उत्तर|प्रतिक्रिया|जवाब|आउटपुट","रखें|रखा|बंद|घेर|लपेट|संलग्न|करें","दोहरे उद्धरण|दोहरा उद्धरण|डबल कोट|दोहरे कोट","नहीं|मत |बिना|यदि|उदाहरण"}
    };
    for(size_t j=0;j<sizeof rules/sizeof *rules;j++){
        const QuoteGrammar*r=rules+j;
        bool directive=control_lexeme(s,r->imperative,true)||(control_lexeme(s,r->declarative,true)&&control_lexeme(s,r->modal,false));
        if(directive&&control_lexeme(s,r->owner,false)&&control_lexeme(s,r->wrapper,false)&&control_lexeme(s,r->quotes,false)&&!control_lexeme(s,r->excluded,false)){
            c->quoted=c->handled=true;return true;
        }
    }
    return false;
}

/* Prefix/suffix controls bind the exact user-supplied literal to an
 * output boundary. The operation, response owner and delimiter are
 * parsed independently, and the literal is never case-folded. */
static bool multilingual_boundary(OutContract*c,const char*raw){
    typedef struct {const char*imperative,*subject,*modal,*owner,*start,*end,*bind,*excluded;} BoundaryGrammar;
    static const BoundaryGrammar rules[]={
        {"start |begin |finish |end |conclude |close ","your |the |this |whole |entire "," must | should | shall | needs to | has to ","response|answer|output|result|text","start|begin","finish|end|conclude|close"," with | using | by writing | by saying "," not | without | if | unless | why | because | example"},
        {"commenc|début|termin|finiss|conclu|achev","votre |ta |la |le "," doit | devrait | faut ","réponse|texte|résultat","commenc|début","termin|finiss|conclu|achev"," par | avec | en disant "," pas | sans | si | parce que | exemple"},
        {"comienz|comienc|empiez|empiec|inicia|termin|finaliz|conclu","tu |su |la |el |toda "," debe | debería | deberá | tiene que ","respuesta|texto|resultado|salida","comienz|comienc|empiez|empiec|inicia","termin|finaliz|conclu"," con | usando | por "," no | sin | si | porque | ejemplo"},
        {"inizia|comincia|termin|conclud|finisci","la |l'intera |tutta |il "," deve | dovrebbe | dovrà ","risposta|testo|risultato","inizia|comincia","termin|conclud|finisc"," con | usando "," non | senza | se | perché | esempio"},
        {"começ|comec|inici|termin|finaliz|conclu","sua |a |toda |o "," deve | deverá | deveria | precisa ","resposta|texto|resultado","começ|comec|inici","termin|finaliz|conclu"," com | usando "," não | sem | se | porque | exemplo"},
        {"начн|начина|заверш|законч|оконч","ваш |весь |ответ |текст |результат "," должен | должна | следует | необходимо ","ответ|текст|результат","начн|начина|начат","заверш|законч|оконч","фраз|слов|выражен|предложен"," не | без | если | потому что | пример"},
        {"用|以|将|將|在|让|讓","整个|整個|你的|您的|回答|回复|回覆|答案|输出|輸出","必须|必須|应该|應該|需要|要","回答|回复|回覆|答案|输出|輸出","开头|開頭|开始|開始|开端|開端","结尾|結尾|结束|結束|末尾","用|以|短语|短語|文字|词语|詞語","不要|不得|不应|不應|无需|不必|禁止|例如|如果"},
        {"अपने|अपना|पूरे|पूरा|इस|निम्न","उत्तर|प्रतिक्रिया|जवाब|आपका|आपके","चाहिए|ज़रूरी|आवश्यक|अनिवार्य","उत्तर|प्रतिक्रिया|जवाब|आउटपुट","शुरू|आरंभ|प्रारंभ","समाप्त|अंत|खत्म","वाक्यांश|शब्द|से|साथ","नहीं|मत |बिना|यदि|उदाहरण"}
    };
    if(strlen(raw)>1200)return false;
    const char*open=NULL,*after=NULL;char*value=NULL;bool colon=false;
    /* Do not treat an apostrophe in a word as an opening quote. */
    for(const char*p=raw;*p;p++){
        if((*p=='\''&&p>raw&&isalnum((unsigned char)p[-1]))||
           (!at(p,"\"")&&!at(p,"“")&&!at(p,"‘")&&!at(p,"«")&&!at(p,"「")&&!at(p,"『")&&*p!='\''))continue;
        char*v=NULL;const char*tail=NULL;
        if(!extract_literal(p,&v,&tail)){free(v);continue;}
        if(open){free(v);free(value);return false;}
        open=p;after=tail;value=v;p=tail-1;
    }
    if(!open){
        /* An unquoted literal requires the explicit phrase delimiter
           and a colon. No trailing topic prose is guessed as a value. */
        const char*p=strchr(raw,':');size_t width=1;
        if(!p){p=strstr(raw,"：");width=3;}
        if(!p)return false;
        open=p;after=raw+strlen(raw);value=chat_trim(p+width);colon=true;
    }
    if(!value||!*value||strlen(value)>512){free(value);return false;}
    ChatBuf skeleton={0};bool ok=cb_addn(&skeleton,raw,(size_t)(open-raw))&&cb_add(&skeleton," ")&&cb_add(&skeleton,after);
    char*fold=ok?chat_uc_map(skeleton.s,skeleton.n,UC_TO_FOLD):NULL;free(skeleton.s);if(!fold){free(value);return false;}
    clean(fold);size_t len=strlen(fold);char *padded=realloc(fold,len+2);if(!padded){free(fold);free(value);return false;}fold=padded;fold[len]=' ';fold[len+1]=0;const char*s=fold;
    static const char*const polite[]={"please ","veuillez ","por favor ","per favore ","пожалуйста, ","пожалуйста ","请","請","कृपया "};
    for(size_t j=0;j<sizeof polite/sizeof *polite;j++)if(at(s,polite[j])){s+=strlen(polite[j]);break;}
    bool result=false;
    /* A colon alone does not identify a boundary literal. */
    bool phrase=control_lexeme(s,"phrase|words|word |expression|frase|parole|frase|фраз|слов|выражен|短语|短語|文字|词语|詞語|वाक्यांश|शब्द",false);
    if((!colon||phrase)&&strlen(s)<320&&!strpbrk(s,"?\";!\r\n")&&!find(s,"？")&&!find(s,"；")){
        for(size_t j=0;j<sizeof rules/sizeof *rules&&!result;j++){
            const BoundaryGrammar*g=rules+j;
            bool directive=control_lexeme(s,g->imperative,true)||(control_lexeme(s,g->subject,true)&&control_lexeme(s,g->modal,false));
            bool first=control_lexeme(s,g->start,false),last=control_lexeme(s,g->end,false);
            if(!directive||first==last||!control_lexeme(s,g->owner,false)||!control_lexeme(s,g->bind,false)||control_lexeme(s,g->excluded,false))continue;
            /* In the six European languages the quoted payload ends
               the control clause. Chinese and Hindi also permit a
               grammatical operator after the quoted operand. */
            const char*tail=after;while(isspace((unsigned char)*tail))tail++;
            if(j<6&&*tail&&strcmp(tail,".")&&strcmp(tail,"。")&&strcmp(tail,"।"))continue;
            if(j>=6&&*tail&&(find(tail,"。")&&strlen(tail)>strlen("。")&&strstr(tail,"。")!=tail+strlen(tail)-strlen("。")))continue;
            char**slot=first?&c->prefix:&c->suffix;
            if(*slot&&strcmp(*slot,value))c->contradictory=true;
            else if(!*slot&&!chat_text(slot,value))break;
            c->handled=result=true;
        }
    }
    free(fold);free(value);return result;
}

/* Cardinality is a quantity, comparison and counted semantic unit.
 * The localized lead must identify an explicit output construction;
 * the trailing noun and qualifiers must consume the entire clause.
 * Numeric content in the task itself is not a formatting contract. */
static bool localized_cardinality(OutContract*c,const char*s){
    typedef struct {const char *lead,*exact,*min,*max,*less,*more;
        const char *units[7];} CountGrammar;
    static const CountGrammar g[]={
        {"utilisez |utilise |écrivez |rédigez |la réponse doit comporter |votre réponse doit comporter |votre réponse doit comprendre |il doit y avoir ","exactement ","au moins ","au plus |pas plus de ","moins de ","plus de ",{"phrase|phrases","paragraphe|paragraphes","mot|mots","caractère|caractères","puce|puces|points à puces","ligne|lignes","élément numéroté|éléments numérotés"}},
        {"usa |use |utiliza |utilice |escribe |escriba |tu respuesta debe incluir |la respuesta debe tener |la respuesta debe consistir en |debe haber ","exactamente ","al menos |como mínimo ","como máximo |a lo sumo |no más de ","menos de ","más de ",{"oración|oraciones|frase|frases","párrafo|párrafos","palabra|palabras","carácter|caracteres","viñeta|viñetas|puntos de viñeta","línea|líneas","elementos numerados|puntos numerados"}},
        {"usa |utilizza |scrivi |la risposta deve contenere |la risposta deve includere |la risposta deve avere |ci devono essere ","esattamente ","almeno ","al massimo |non più di ","meno di ","più di ",{"frase|frasi","paragrafo|paragrafi","parola|parole","carattere|caratteri","punti elenco|punti elenco puntati","riga|righe","punti numerati|elementi numerati"}},
        {"use |utilize |escreva |sua resposta deve incluir |a resposta deve incluir |a resposta deve ter |deve haver ","exatamente ","pelo menos |no mínimo ","no máximo |não mais de ","menos de ","mais de ",{"frase|frases","parágrafo|parágrafos","palavra|palavras","caractere|caracteres","marcadores|pontos de marcadores","linha|linhas","itens numerados|pontos numerados"}},
        {"используйте |напишите |в ответе должно быть |в ответе должны быть |ответ должен состоять из |ответ должен включать ","ровно |точно ","не менее |как минимум ","не более |максимум ","меньше |менее ","больше |более ",{"предложение|предложения|предложений","абзац|абзаца|абзацев","слово|слова|слов","символ|символа|символов","маркированных пункта|маркированных пунктов","строка|строки|строк","нумерованных пункта|нумерованных пунктов"}},
        {"请使用|使用|请写|回答应包含|回答必须包含|回复应包含|你的回答必须包含|您的回复必须包含|答案应包含","恰好|正好|刚好","至少|不少于","至多|最多|不超过","少于","多于|超过",{"句话|个句子|句","个段落|段落|段","个词|个单词|词","个字符|字符|字","个项目符号|个要点","行|个行","个编号项|个编号列表项"}},
        {"उत्तर में |आपके उत्तर में |अपने उत्तर में |जवाब में ","ठीक |बिल्कुल ","कम से कम ","अधिकतम |ज़्यादा से ज़्यादा ","से कम ","से अधिक ",{"वाक्य होने चाहिए|वाक्य हों|वाक्य लिखें","अनुच्छेद होने चाहिए|अनुच्छेद हों|पैराग्राफ होने चाहिए","शब्द होने चाहिए|शब्द हों","अक्षर होने चाहिए|अक्षर हों","बुलेट पॉइंट होने चाहिए","पंक्तियाँ होनी चाहिए|पंक्तियाँ हों","क्रमांकित बिंदु होने चाहिए"}}
    };
    static const int ids[]={OUT_SENTENCES,OUT_PARAGRAPHS,OUT_WORDS,OUT_CHARACTERS,OUT_BULLETS,OUT_LINES,OUT_NUMBERED};
    if(strlen(s)>300||strpbrk(s,"\"?;!\r\n"))return false;
    for(size_t j=0;j<sizeof g/sizeof *g;j++){
        const char *q=NULL;
        for(const char*p=g[j].lead;*p;){const char*z=strchr(p,'|');size_t n=z?(size_t)(z-p):strlen(p);if(!strncmp(s,p,n)){q=s+n;break;}if(!z)break;p=z+1;}
        if(!q)continue;
        const char*ops[]={g[j].exact,g[j].min,g[j].max,g[j].less,g[j].more};int mode=-1;
        for(int m=0;m<5&&mode<0;m++)for(const char*p=ops[m];*p;){const char*z=strchr(p,'|');size_t n=z?(size_t)(z-p):strlen(p);if(!strncmp(q,p,n)){q+=n;mode=m;break;}if(!z)break;p=z+1;}
        size_t n=0;if(!quantity(&q,&n))continue;
        while(*q==' ')q++;
        for(size_t u=0;u<sizeof ids/sizeof *ids;u++)for(const char*p=g[j].units[u];*p;){
            const char*z=strchr(p,'|');size_t k=z?(size_t)(z-p):strlen(p);
            if(!strncmp(q,p,k)&&!q[k]){
                size_t lo=n,hi=n;
                if(mode==1)hi=SIZE_MAX;else if(mode==2)lo=0;else if(mode==3){lo=n?0:1;hi=n?n-1:0;}else if(mode==4){lo=n+1;hi=SIZE_MAX;}
                if(lo&&ids[u]==OUT_BULLETS)c->bullets=true;
                if(lo&&ids[u]==OUT_NUMBERED)c->numbered=true;
                return range_add(c,ids[u],lo,hi);
            }
            if(!z)break;
            p=z+1;
        }
    }
    return false;
}

/* Complete localized control clauses have the same subject/predicate/
 * operand structure as English. Input lexemes are locale adapters, not
 * response text. Consume the whole clause; never infer a constraint
 * from just the presence of a number and a noun. */
static const char *locale_take(const char*s,const char*options){
    const char *best=NULL;size_t longest=0;
    for(const char*p=options;*p;){
        const char*z=strchr(p,'|');size_t n=z?(size_t)(z-p):strlen(p);
        if(n>longest&&!strncmp(s,p,n)){longest=n;best=s+n;}
        if(!z)break;
        p=z+1;
    }
    return best;
}
static const char *locale_space(const char*s){while(*s==' '||*s=='\t')s++;return s;}
typedef struct {
    const char *polite,*owner,*modal,*verb,*imperative,*exact,*min,*max,*less,*more;
    const char *units[10],*tails;
} LocaleCountGrammar;
static const LocaleCountGrammar locale_counts[]={
    {"veuillez |s'il vous plaît, |s'il te plaît, ","votre réponse |ta réponse |la réponse |le texte |votre texte |la sortie |le résultat ","doit |devrait |devra |doivent ","contenir |comporter |comprendre |inclure |avoir |être composée de |être composé de |se composer de |consister en ","utilisez |utilise |écrivez |écris |rédigez |rédige |répondez en |réponds en |faites |fais ","exactement |précisément ","au moins |un minimum de ","au plus |pas plus de |un maximum de ","moins de ","plus de ",
     {"phrase|phrases","paragraphe|paragraphes","mot|mots","caractère|caractères","puce|puces|points à puces|point à puce","ligne|lignes","élément numéroté|éléments numérotés","lettre|lettres","section|sections","titre|titres"}," au total| dans votre réponse| dans la réponse| dans ta réponse"},
    {"por favor, |por favor ","tu respuesta |su respuesta |la respuesta |el texto |tu texto |la salida |el resultado ","debe |debería |deberá |tiene que |ha de ","contener |incluir |tener |consistir en |estar compuesta de |estar compuesto de |constar de |ser de ","usa |use |utiliza |utilice |escribe |escriba |redacta |responde con |responda con |responde en ","exactamente |justo ","al menos |como mínimo |un mínimo de ","como máximo |a lo sumo |no más de |un máximo de ","menos de ","más de ",
     {"oración|oraciones|frase|frases","párrafo|párrafos","palabra|palabras","carácter|caracteres","viñeta|viñetas|punto de viñeta|puntos de viñeta","línea|líneas","elementos numerados|puntos numerados","letra|letras","sección|secciones","título|títulos"}," en total| en tu respuesta| en la respuesta| en su respuesta"},
    {"per favore, |per favore ","la tua risposta |la risposta |il testo |il risultato |il tuo testo |l'output ","deve |dovrebbe |dovrà ","contenere |includere |avere |consistere in |essere composta da |essere composto da |essere di ","usa |utilizza |scrivi |scriva |redigi |rispondi con |rispondi in ","esattamente |precisamente ","almeno |come minimo |un minimo di ","al massimo |non più di |un massimo di ","meno di ","più di ",
     {"frase|frasi","paragrafo|paragrafi","parola|parole","carattere|caratteri","punti elenco|punti elenco puntati|punto elenco","riga|righe","punti numerati|elementi numerati","lettera|lettere","sezione|sezioni","titolo|titoli"}," in totale| nella risposta| nella tua risposta"},
    {"por favor, |por favor ","sua resposta |a sua resposta |a resposta |o texto |o resultado |seu texto |a saída ","deve |deverá |deveria |precisa ","conter |incluir |ter |consistir em |ser composta por |ser composto por |ser de ","use |utilize |escreva |redija |responda com |responda em ","exatamente |precisamente ","pelo menos |no mínimo |um mínimo de ","no máximo |não mais de |um máximo de ","menos de ","mais de ",
     {"frase|frases","parágrafo|parágrafos","palavra|palavras","caractere|caracteres","marcadores|pontos de marcadores|tópicos|pontos com marcadores","linha|linhas","itens numerados|pontos numerados","letra|letras","seção|seções","título|títulos"}," no total| em sua resposta| na resposta| na sua resposta"},
    {"пожалуйста, |пожалуйста ","ваш ответ |твой ответ |ответ |текст |ваш текст |результат ","должен |должна |должно |следует ","содержать |включать |состоять из |иметь |быть из ","используйте |используй |напишите |напиши |ответьте |ответь ","ровно |точно ","не менее |как минимум |минимум ","не более |максимум |как максимум ","меньше |менее ","больше |более ",
     {"предложение|предложения|предложений","абзац|абзаца|абзацев","слово|слова|слов","символ|символа|символов","маркированный пункт|маркированных пункта|маркированных пунктов|пунктов списка","строка|строки|строк","нумерованных пункта|нумерованных пунктов","буква|буквы|букв","раздел|раздела|разделов","заголовок|заголовка|заголовков"}," всего| в ответе| в вашем ответе"},
    {"请|請","你的回答|您的回答|你的回复|您的回复|回答|回复|答案|输出|輸出|文本","必须|必須|应该|應該|应当|應當|应|要|需要","包含|包括|含有|有|由|为|為|使用|写|寫","使用|写|寫|用|列出|回答","恰好|正好|刚好|剛好|准确|準確","至少|不少于|不少於|最少","至多|最多|不超过|不超過","少于|少於","多于|多於|超过|超過",
     {"句话|個句子|个句子|句子|句","个段落|個段落|段落|段","个词|個詞|个单词|個單詞|单词|單詞|词|詞","个字符|個字符|字符|字","个项目符号|個項目符號|个要点|個要點","行|个行|個行","个编号项|個編號項|个编号列表项","字母|个字母|個字母","个部分|個部分|节|節","个标题|個標題|标题|標題"},"组成|組成"},
    {"कृपया, |कृपया ","आपके उत्तर में |अपने उत्तर में |उत्तर में |जवाब में |आपके जवाब में |आपकी प्रतिक्रिया में ","होना चाहिए |होने चाहिए ","","लिखें |लिखिए |उपयोग करें ","ठीक |बिल्कुल ","कम से कम |न्यूनतम ","अधिकतम |ज़्यादा से ज़्यादा |ज्यादा से ज्यादा ","से कम ","से अधिक ",
     {"वाक्य","अनुच्छेद|पैराग्राफ","शब्द","अक्षर","बुलेट पॉइंट|बुलेट बिंदु","पंक्तियाँ|पंक्तियां|पंक्ति","क्रमांकित बिंदु","वर्ण","खंड|भाग","शीर्षक"}," होने चाहिए| हों| होना चाहिए| लिखें| लिखिए| शामिल करें| होने चाहिये| होने जरूरी हैं| होनी चाहिए| होनी चाहिये"}
};
static bool locale_quantity(const char **s,size_t *n,size_t locale){
    static const MdCardLocale map[]={MD_CARD_FR,MD_CARD_ES,MD_CARD_IT,MD_CARD_PT,MD_CARD_RU,MD_CARD_ZH,MD_CARD_HI};
    if(locale>=sizeof map/sizeof *map)return false;
    if(quantity(s,n))return true;
    size_t used=0,value=0;
    if(!md_cardinal_prefix(*s,map[locale],100000u,&value,&used))return false;
    *s+=used;*n=value;return true;
}
/* Explicit closed intervals: require both endpoints and the locale's
 * conjunction, preserving reversed intervals as contradictory rather
 * than silently reordering them. */
static bool locale_interval(const char **cursor,size_t locale,OutRange *out){
    static const char *const heads[]={"entre ","entre ","tra |fra ","entre ","между ","介于|介於|在","", "between "};
    static const char *const joins[]={"et ","y ","e ","e ","и ","和|与|與|到|至","", "and "};
    if(locale>=sizeof heads/sizeof *heads||locale==6)return false;
    const char *p=locale_take(*cursor,heads[locale]);
    if(!p)return false;
    p=locale_space(p);size_t lo=0,hi=0;
    if(!(locale==7?quantity(&p,&lo):locale_quantity(&p,&lo,locale)))return false;
    p=locale_space(p);const char *q=locale_take(p,joins[locale]);if(!q)return false;
    p=locale_space(q);
    if(!(locale==7?quantity(&p,&hi):locale_quantity(&p,&hi,locale)))return false;
    *cursor=locale_space(p);*out=(OutRange){lo,hi,true};return true;
}
static bool locale_output_count(OutContract*c,const char*s){
    static const int units[]={OUT_SENTENCES,OUT_PARAGRAPHS,OUT_WORDS,OUT_CHARACTERS,OUT_BULLETS,OUT_LINES,OUT_NUMBERED,OUT_LETTERS};
    if(strlen(s)>320||strpbrk(s,"\"?:;!\r\n")||find(s,"“")||find(s,"”")||find(s,"："))return false;
    for(size_t l=0;l<sizeof locale_counts/sizeof *locale_counts;l++){
        const LocaleCountGrammar*g=locale_counts+l;const char*p=s,*q=locale_take(p,g->polite);
        if(q)p=locale_space(q);
        q=locale_take(p,g->owner);
        bool owned=q!=NULL;
        if(owned){
            p=locale_space(q);q=locale_take(p,g->modal);
            if(q)p=locale_space(q);
            else if(l<5)continue;
            q=locale_take(p,g->verb);if(q)p=locale_space(q);else if(l<5)continue;
        }else{q=locale_take(p,g->imperative);if(!q)continue;p=locale_space(q);}
        int mode=0;
        const char*ops[]={g->exact,g->min,g->max,g->less,g->more};
        for(int m=0;m<5;m++){q=locale_take(p,ops[m]);if(q){mode=m;p=locale_space(q);break;}}
        size_t n=0;OutRange interval={0};
        if(mode==0&&locale_interval(&p,l,&interval)){}
        else if(!locale_quantity(&p,&n,l))continue;
        p=locale_space(p);
        for(size_t u=0;u<sizeof units/sizeof *units;u++){
            q=locale_take(p,g->units[u]);if(!q)continue;
            if(*q){const char*tail=locale_take(q,g->tails);if(!tail||*tail)continue;}
            size_t lo=n,hi=n;if(interval.active){lo=interval.min;hi=interval.max;}
            else if(mode==1)hi=SIZE_MAX;else if(mode==2)lo=0;else if(mode==3){lo=n?0:1;hi=n?n-1:0;}else if(mode==4){lo=n+1;hi=SIZE_MAX;}
            if(units[u]==OUT_BULLETS&&lo)c->bullets=true;
            if(units[u]==OUT_NUMBERED&&lo)c->numbered=true;
            return range_add(c,units[u],lo,hi);
        }
    }
    return false;
}

/* 数量条件を表層文型ではなく所有者・操作・比較・数量・単位の
 * 構成として解く。各語句は入力の辞書項目で、条件の実現は従来と
 * 同じ OutContract に集約する。未知の主題語を削除しない。 */
typedef struct {
    const char *owner,*imperative,*modal,*verb,*glue,*highlight,*bullet,*section;
} FlexCountLex;
static const FlexCountLex flex_count_lex[]={
    {"dans votre réponse|dans la réponse|votre réponse|ta réponse|la réponse|le texte|votre texte|la sortie","veuillez|utilisez|utilise|rédigez|écrivez|répondez|respectez|faites","doit|doivent|devrait|devra|il faut","contenir|comporter|comprendre|inclure|avoir|consister|se composer|constituer","en tout|au total|un total de|au format markdown|en markdown|dans le texte|en|de|des|du|d'|avec|être|est|au|le|la|les","mettez en évidence|surlignez|soulignez","points de liste à puces|éléments de liste à puces|puces markdown|points à puces","sections mises en évidence|sections surlignées|sections"},
    {"en tu respuesta|en su respuesta|en la respuesta|tu respuesta|su respuesta|la respuesta|el texto|la salida","por favor|utiliza|utilice|usa|use|escribe|escriba|responde|responda|redacta","debe|debería|deberá|tiene que|ha de|deben","contener|incluir|tener|consistir|constar|estar compuesta|estar compuesto","en total|un total de|en formato markdown|en markdown|en el texto|en|de|del|con|ser|el|la|los|las","resalta|resalte|destaca|destaque","puntos de lista con viñetas|elementos con viñetas|viñetas markdown|puntos de viñeta","secciones resaltadas|secciones destacadas|secciones"},
    {"nella tua risposta|nella risposta|la tua risposta|la risposta|il testo|il risultato|l'output","per favore|usa|utilizza|scrivi|scriva|rispondi|redigi","deve|devono|dovrebbe|dovrà","contenere|includere|avere|consistere|essere composta|essere composto","in totale|un totale di|in formato markdown|in markdown|nel testo|in|di|da|con|essere|il|la|i|le","evidenzia|evidenziare|metti in evidenza","punti elenco puntati|elementi di elenco puntato|punti elenco markdown|punti elenco","sezioni evidenziate|sezioni"},
    {"em sua resposta|na sua resposta|na resposta|sua resposta|a sua resposta|a resposta|o texto|a saída","por favor|use|utilize|escreva|redija|responda","deve|devem|deverá|deveria|precisa","conter|incluir|ter|consistir|ser composta|ser composto","ao todo|no total|um total de|em formato markdown|em markdown|no texto|em|de|por|com|ser|o|a|os|as","destaque|realce|destacar","itens de lista com marcadores|pontos com marcadores|marcadores markdown|pontos de marcadores","seções destacadas|seções realçadas|seções"},
    {"в вашем ответе|в ответе|ваш ответ|ответ|текст|результат","пожалуйста|используйте|напишите|сделайте|ответьте|включите","должен|должна|должно|должны|следует|нужно","содержать|включать|состоять|иметь","всего|в общей сложности|в формате markdown|в markdown|в тексте|из|в|с|быть","выделите|выделять|подчеркните","маркированных пунктов|маркированных пункта|пунктов маркированного списка|маркированный пункт","выделенных разделов|выделенных раздела|разделов|раздела"},
    {"你的回答中|您的回答中|回答中|回复中|在回答中|在回复中|你的回答|您的回答|回答|回复|输出|文本","请|请写|请用|请确保|使用|写出|写","必须|应当|应该|应|需要|须","包含|包括|采用|使用|有|组成","总共|一共|总计|共|用markdown格式|以markdown格式|用markdown|以markdown|格式|中|内|由","突出显示|高亮|强调|标记","个项目符号|个项目列表项|个项目符号列表项|个要点|条项目符号","个高亮部分|个突出显示的部分|个部分|个章节|个段落"},
    {"आपके उत्तर में|अपने उत्तर में|उत्तर में|आपका उत्तर|उत्तर|जवाब|आपके जवाब में|जवाब में","कृपया|लिखिए|लिखें|दीजिए|दें|करें|कीजिए|सुनिश्चित करें","होने चाहिए|होना चाहिए|होनी चाहिए|चाहिए|होने चाहिये","शामिल करें|शामिल हों|रखें|शामिल|लिखें|हो","कुल मिलाकर|कुल|मार्कडाउन प्रारूप में|मार्कडाउन में|में|से|के|की|का|और","हाइलाइट करें|हाइलाइट|उजागर करें","बुलेट पॉइंट्स|बुलेट पॉइंट|बुलेट बिंदु|बुलेट बिंदुओं","हाइलाइट किए गए अनुभाग|खंड|अनुभाग"},
    {"in your entire response|in your response|in your answer|in the response|in the answer|your entire response|your whole response|your response|your answer|the response|the answer|the output|your output|the text|your text","please|ensure|make sure|use|write|format|answer|respond|provide|include|contain|there should be|there must be|there shall be","must|should|shall|needs to|need to|has to|required to","contain|include|consist of|have|comprise|composed of|be|using","a total of|in total|in all|overall|in markdown format|using markdown|with markdown|markdown format|in markdown|with markdown syntax|long|in|as|with|of|a|an|the|and","highlight|emphasize|mark as emphasized","markdown bullet points|bullet list items|bulleted list items|bullet points|bullet point|bullets|bullet","highlighted sections|emphasized sections|sections|section"}
};
static const char* flex_take(const char*s,const char*options,bool joined){
    if(!options)return NULL;
    size_t longest=0;
    for(const char*p=options;*p;){
        const char*z=strchr(p,'|');size_t n=z?(size_t)(z-p):strlen(p);
        while(n&&isspace((unsigned char)p[n-1]))n--;
        if(n>longest&&!strncmp(s,p,n)){
            unsigned char next=(unsigned char)s[n];
            if(joined||!next||isspace(next)||next==','||next=='.'||next==';'||next==':'||next=='!'||next=='?')longest=n;
        }
        if(!z)break;
        p=z+1;
    }
    return longest?s+longest:NULL;
}
static bool flex_output_count(OutContract*c,const char*s){
    static const char*const english_ops[]={"exactly|precisely","at least|no less than|a minimum of","at most|no more than|a maximum of","less than|fewer than","more than"};
    static const char*const english_units[]={"sentences|sentence","paragraphs|paragraph","words|word","characters|character","bullet points|bullet point|bullets|bullet","lines|line","numbered list items|numbered list item|numbered items|numbered item","letters|letter","sections|section","titles|title"};
    static const int ids[]={OUT_SENTENCES,OUT_PARAGRAPHS,OUT_WORDS,OUT_CHARACTERS,OUT_BULLETS,OUT_LINES,OUT_NUMBERED,OUT_LETTERS,OUT_HIGHLIGHTS,OUT_TITLES};
    if(strlen(s)>500||strpbrk(s,"\"?:;!\r\n")||find(s,"“")||find(s,"”")||find(s,"「")||find(s,"："))return false;
    for(size_t l=0;l<sizeof flex_count_lex/sizeof *flex_count_lex;l++){
        bool joined=l==5,english=l==7;const FlexCountLex*g=flex_count_lex+l;
        /* 英語は既存の専用文法が処理する。異なる文法による同一
           条件の二重解釈を防ぎ、他言語の補完経路を分離する。 */
        if(english)continue;
        const LocaleCountGrammar*local=english?NULL:locale_counts+l;
        const char*ops[5];for(int i=0;i<5;i++)ops[i]=english?english_ops[i]:i==0?local->exact:i==1?local->min:i==2?local->max:i==3?local->less:local->more;
        const char*p=s;bool owner=false,action=false,imperative=false,highlight=false,number=false,comparison=false,fail=false;size_t value=0;int unit=-1,mode=0;
        for(unsigned tokens=0;*p&&tokens<35;tokens++){
            while(isspace((unsigned char)*p)||*p==','||at(p,"，")||at(p,"、"))p+=at(p,"，")||at(p,"、")?3:1;
            if(!*p)break;
            const char*q=p,*best=NULL;int role=-1,which=-1;
#define PICK(opts,r,w) do{const char*z=flex_take(p,(opts),joined);if(z&&(!best||z>best)){best=z;role=(r);which=(w);}}while(0)
            PICK(g->owner,0,0);PICK(g->imperative,1,0);PICK(g->modal,2,0);PICK(g->verb,3,0);PICK(g->glue,4,0);PICK(g->highlight,5,0);
            for(int i=0;i<5;i++)PICK(ops[i],6,i);
            for(int i=0;i<10;i++)PICK(english?english_units[i]:local->units[i],7,i);
            PICK(g->bullet,7,4);PICK(g->section,7,8);
            if(!english){PICK(local->owner,0,0);PICK(local->imperative,1,0);PICK(local->modal,2,0);PICK(local->verb,3,0);PICK(local->polite,4,0);PICK(local->tails,4,0);}
            size_t v=0;bool num=english?quantity(&q,&v):locale_quantity(&q,&v,l);
            if(num&&q>p&&(!best||q>best)&&(joined||!*q||isspace((unsigned char)*q)||*q==',')){best=q;role=8;}
#undef PICK
            if(!best){fail=true;break;}
            if(role==0)owner=true;
            if(role==1){imperative=true;action=true;}
            if(role==2||role==3)action=true;
            if(role==5){highlight=true;imperative=true;action=true;}
            if(role==6){if(comparison&&mode!=which){fail=true;break;}comparison=true;mode=which;}
            if(role==7){if(unit>=0){fail=true;break;}unit=which;}
            if(role==8){if(number){fail=true;break;}number=true;value=v;}
            p=best;
        }
        if(fail||*p||!number||value>100000||unit<0||!action||(!owner&&!imperative)||(unit==8&&!highlight)||(highlight&&unit!=8))continue;
        size_t lo=value,hi=value;
        if(mode==1)hi=SIZE_MAX;else if(mode==2)lo=0;else if(mode==3){lo=value?0:1;hi=value?value-1:0;}else if(mode==4){lo=value+1;hi=SIZE_MAX;}
        if(ids[unit]==OUT_BULLETS&&lo)c->bullets=true;
        if(ids[unit]==OUT_NUMBERED&&lo)c->numbered=true;
        return range_add(c,ids[unit],lo,hi);
    }
    return false;
}

/* Localized prohibitions of comma punctuation share one output
 * predicate. Owner, operator and punctuation noun are independent.
 * A complete directive is required; quoted examples remain content. */
typedef struct {const char *polite,*owner,*neg,*comma,*tail;} LocaleComma;
static const LocaleComma locale_commas[]={
    {"veuillez |s'il vous plaît, ", "dans toute votre réponse, |dans votre réponse, |dans la réponse, ", "n'utilisez pas |n'utilise pas |ne mettez pas |évitez |évite |abstenez-vous d'utiliser ", "de virgules|les virgules|toute virgule|des virgules|aucune virgule|virgules", " dans votre réponse| dans la réponse| dans tout le texte"},
    {"por favor, |por favor ", "en toda tu respuesta, |en toda su respuesta, |en tu respuesta, |en la respuesta, ", "no uses |no utilices |no use |no utilice |evita |evite |abstente de usar ", "ninguna coma|ningún tipo de coma|las comas|comas", " en tu respuesta| en su respuesta| en la respuesta"},
    {"per favore, |per favore ", "in tutta la tua risposta, |nella tua risposta, |nella risposta, ", "non usare |non utilizzare |non usi |evita |evitare |astieniti dall'usare ", "alcuna virgola|le virgole|virgole", " nella risposta| nella tua risposta"},
    {"por favor, |por favor ", "em toda a sua resposta, |na sua resposta, |na resposta, |em sua resposta, ", "não use |não utilize |não inclua |evite |abstenha-se de usar ", "nenhuma vírgula|as vírgulas|vírgulas", " na resposta| em sua resposta| na sua resposta"},
    {"пожалуйста, |пожалуйста ", "во всём ответе, |во всем ответе, |в вашем ответе, |в ответе, ", "не используйте |не используй |не употребляйте |избегайте |воздержитесь от использования ", "никаких запятых|запятые|запятых|запятую", " в ответе| в вашем ответе"},
    {"请|請", "在整个回答中|在整個回答中|在你的回答中|在回答中|在您的回复中|在回复中", "不要使用|不得使用|避免使用|禁止使用|请勿使用|請勿使用", "任何逗号|任何逗號|逗号|逗號", "在回答中|在回复中"},
    {"कृपया ", "अपने पूरे उत्तर में, |अपने उत्तर में, |आपके उत्तर में, |उत्तर में, ", "उपयोग न करें |इस्तेमाल न करें |न इस्तेमाल करें |न उपयोग करें |बचें ", "अल्पविराम|कॉमा|किसी भी अल्पविराम", " अपने उत्तर में| उत्तर में"},
};
static bool locale_tail_equal(const char *p,const char *tails){
    p=locale_space(p);if(!*p)return true;
    const char *q=locale_take(p,tails);if(q&&!*q)return true;
    /* Owner tails are stored with their leading separator. */
    for(const char*t=tails;*t;){const char*z=strchr(t,'|');size_t n=z?(size_t)(z-t):strlen(t);while(n&&*t==' '){t++;n--;}if(strlen(p)==n&&!strncmp(p,t,n))return true;if(!z)break;t=z+1;}
    return false;
}
static bool locale_comma_control(OutContract *c,const char *fold){
    if(strlen(fold)>900||strchr(fold,'?')||find(fold,"？"))return false;
    for(size_t l=0;l<sizeof locale_commas/sizeof *locale_commas;l++){
        const LocaleComma *g=locale_commas+l;
        const char*p=fold,*q=locale_take(p,g->polite);if(q)p=locale_space(q);
        q=locale_take(p,g->owner);if(q){p=locale_space(q);if(*p==',')p=locale_space(p+1);if(at(p,"，"))p=locale_space(p+3);}
        const char *neg=locale_take(p,g->neg);
        if(neg){
            q=locale_take(locale_space(neg),g->comma);
            if(q&&locale_tail_equal(q,g->tail)){c->no_comma=c->handled=true;return true;}
        }
        /* Postposed prohibitions in languages with verb-final order. */
        if(l==6&&(q=locale_take(p,g->comma))){
            q=locale_space(q);if(at(q,"का "))q+=strlen("का ");
            const char *z=locale_take(q,"उपयोग न करें|इस्तेमाल न करें|का प्रयोग न करें|प्रयोग न करें");
            if(z&&!*z){c->no_comma=c->handled=true;return true;}
        }
    }
    return false;
}

/* Localized structural controls compile the same paragraph, emphasis and
 * divider operators. Distinguish a grammar's fixed instruction tokens
 * from the opaque literal selected by the user. */
typedef struct {
    const char *exist,*highlight,*para,*begin,*word,*divider_subject,*divider_verb,*divider_type;
} LocaleLayout;
static const LocaleLayout locale_layouts[]={
    {"il doit y avoir |il devrait y avoir |il faut ","mettez en évidence |mettez en valeur |surlignez |soulignez |mettez en surbrillance ","le paragraphe |paragraphe "," doit commencer par | devrait commencer par | doit débuter par ","le mot |un mot ","les paragraphes |chaque paragraphe ","sont séparés par |doivent être séparés par |est séparé par ","le séparateur markdown|un séparateur markdown|la ligne horizontale markdown|le diviseur markdown|le séparateur de markdown"},
    {"debe haber |debería haber |tiene que haber ","resalta |resalte |destaca |destaque ","el párrafo |párrafo "," debe comenzar con | debe empezar con | debería comenzar con ","la palabra |una palabra ","los párrafos |cada párrafo ","se separan con |se separan por |deben separarse con |deben estar separados por ","el separador markdown|un separador markdown|el divisor markdown|el divisor de markdown|el separador de markdown"},
    {"ci devono essere |ci dovrebbero essere |devono esserci ","evidenzia |evidenzi |metti in evidenza ","il paragrafo |paragrafo "," deve iniziare con | deve cominciare con | dovrebbe iniziare con ","la parola |una parola ","i paragrafi |ogni paragrafo ","sono separati da |devono essere separati da |è separato da ","il separatore markdown|un separatore markdown|il divisore markdown|il separatore di markdown"},
    {"deve haver |deveria haver |devem existir ","destaque |realce |enfatize ","o parágrafo |parágrafo "," deve começar com | deve iniciar com | deveria começar com ","a palavra |uma palavra ","os parágrafos |cada parágrafo ","são separados por |devem ser separados por |é separado por ","o separador markdown|um separador markdown|o divisor markdown|o divisor de markdown|o separador de markdown"},
    {"должно быть |должны быть |необходимо ","выделите |выдели |подчеркните ","абзац |параграф "," должен начинаться с | должен начинаться словом | должен начинаться со ","слова |словом ","абзацы |каждый абзац ","разделяются |должны разделяться |разделяется ","разделителем markdown|разделителем в markdown|горизонтальной линией markdown"},
    {"应有|应该有|必须有|应该包含|应包含","突出显示|强调|高亮|标记","第","段必须以|段应以|段落必须以|段落应以","单词|词语|词","段落|每个段落","之间用|之间使用|使用|用","markdown分隔符|markdown 分隔符|markdown水平线|markdown 水平线"},
    {"","हाइलाइट करें |उजागर करें |प्रमुखता दें ","अनुच्छेद |पैराग्राफ "," का पहला शब्द | को शुरू करें ","शब्द ","अनुच्छेदों |पैराग्राफों ","को अलग करें |को अलग किया जाए ","मार्कडाउन विभाजक|मार्कडाउन डिवाइडर"}
};
static bool locale_layout_tail(const char*p,const char*options){
    while(*p==' ')p++;
    if(!*p)return true;
    const char*q=locale_take(p,options);return q&&!*q;
}
/* Convert the cursor in a folded grammatical prefix back to its exact
 * raw byte boundary. Case-fold expansion is not a valid byte offset. */
static const char *locale_raw_cursor(const char*raw,const char*fold,const char*cursor){
    size_t n=(size_t)(cursor-fold);
    if(n>strlen(raw))return NULL;
    char *test=chat_uc_map(raw,n,UC_TO_FOLD);
    bool same=test&&strlen(test)==n&&!memcmp(test,fold,n);free(test);
    return same?raw+n:NULL;
}
/* Placement of a literal has three independent operands: the operation,
 * the response boundary and its original text. Accept both "append X at
 * the end of the answer" and "at the end of the answer, add X". Only
 * fully consumed clauses qualify; an explanation about appending does not. */
/* A numbered section layout is a count of independently titled
 * sections, not highlighted spans or numbered list items. The same
 * semantic operator is available in each supported surface language.
 * Optional user-provided labels are opaque literals. */
static bool numbered_section_control(OutContract*c,const char*raw,const char*fold){
    typedef struct {const char*polite,*lead,*unit,*marker,*label;} SectionGrammar;
    static const SectionGrammar g[]={
        {"veuillez |s'il vous plaît, ","divisez votre réponse en |divise ta réponse en |organisez votre réponse en |structurez votre réponse en |votre réponse doit comporter |votre réponse doit contenir ","sections numérotées|parties numérotées","avec le libellé |avec le titre |avec l'étiquette ","Section"},
        {"por favor, |por favor ","divide tu respuesta en |divida su respuesta en |organiza tu respuesta en |organice su respuesta en |estructura tu respuesta en |tu respuesta debe contener |la respuesta debe contener ","secciones numeradas|partes numeradas","con la etiqueta |con el encabezado |con el título ","Sección"},
        {"per favore, |per favore ","dividi la tua risposta in |suddividi la risposta in |organizza la risposta in |struttura la tua risposta in |la risposta deve contenere ","sezioni numerate|parti numerate","con l'etichetta |con il titolo ","Sezione"},
        {"por favor, |por favor ","divida sua resposta em |divida a resposta em |organize sua resposta em |estruture a resposta em |sua resposta deve conter |a resposta deve conter ","seções numeradas|partes numeradas","com o rótulo |com o título |com a etiqueta ","Seção"},
        {"пожалуйста, |пожалуйста ","разделите ответ на |разделите свой ответ на |разбейте ответ на |структурируйте ответ в |ответ должен содержать ","нумерованных раздела|нумерованных разделов|нумерованный раздел|пронумерованных раздела|пронумерованных разделов","с заголовком |с меткой ","Раздел"},
        {"请|請","将回答分成|将回复分成|将答案分成|將回答分成|將回覆分成|回答必须包含|回答必須包含","个编号部分|个编号章节|個編號部分|個編號章節|个编号的部分|個編號的部分","标题为|標題為|标签为|標籤為","部分"},
        {"कृपया ","अपने उत्तर को |उत्तर को |अपने जवाब को ","क्रमांकित खंडों में विभाजित करें|क्रमांकित भागों में बाँटें|क्रमांकित भागों में विभाजित करें","शीर्षक के साथ |लेबल के साथ ","खंड"},
        {"please ","divide your response into |divide your answer into |divide the response into |organize your response into |organise your response into |structure your response into |structure your answer into |your response must contain |your response must have |your answer must contain ","numbered sections|numbered parts|numbered section","with the label |with the heading |with the title ","Section"}
    };
    if(strlen(raw)>700||strchr(raw,'?')||find(raw,"？"))return false;
    for(size_t l=0;l<sizeof g/sizeof *g;l++){
        const char*s=fold,*p=locale_take(s,g[l].polite);if(p)s=locale_space(p);
        p=locale_take(s,g[l].lead);if(!p)continue;
        p=locale_space(p);size_t count=0;
        if(!(l==7?quantity(&p,&count):locale_quantity(&p,&count,l))||!count||count>64)continue;
        p=locale_space(p);const char*q=locale_take(p,g[l].unit);if(!q)continue;
        q=locale_space(q);char*label=NULL;
        if(*q){
            q=locale_take(q,g[l].marker);if(!q)continue;
            const char*a=locale_raw_cursor(raw,fold,locale_space(q));const char*tail=NULL;
            if(!a||!extract_literal(a,&label,&tail)||*locale_space(tail)||!label||!*label||strlen(label)>64||strpbrk(label,"\r\n")){free(label);continue;}
        }else label=chat_dup(g[l].label);
        if(!label)return false;
        OutRule r={OS_ALL,OM_SECTION,0,label,{count,count,true}};
        bool ok=rule_insert(c,&r,false);free(label);return ok;
    }
    return false;
}

static bool localized_literal_placement(OutContract*c,const char*raw,const char*fold){
    typedef struct {const char*polite,*verb,*typed,*first,*last;} Placement;
    static const Placement rules[]={
        {"please ","add |append |insert |write |place ","the exact phrase |the following phrase |the words |the phrase |the word ",
         "at the beginning of your response|at the beginning of the response|at the beginning of your answer|at the start of your response|at the start of your answer",
         "at the end of your response|at the end of the response|at the end of your answer|at the end of the answer"},
        {"veuillez |s'il vous plaît, ","ajoutez |ajoute |insérez |insère |écrivez |écris |placez |place ","la phrase exacte |la phrase suivante |la phrase |les mots |le mot ",
         "au début de votre réponse|au début de la réponse|au début de ta réponse",
         "à la fin de votre réponse|à la fin de la réponse|à la fin de ta réponse"},
        {"por favor, |por favor ","añade |añada |agrega |agregue |incluye |incluya |escribe |escriba |coloca |coloque ","la frase exacta |la siguiente frase |la frase |las palabras |la palabra ",
         "al comienzo de tu respuesta|al inicio de tu respuesta|al principio de tu respuesta|al comienzo de la respuesta|al principio de la respuesta",
         "al final de tu respuesta|al final de su respuesta|al final de la respuesta"},
        {"per favore, |per favore ","aggiungi |aggiunga |inserisci |inserisca |scrivi |scriva |metti ","la frase esatta |la seguente frase |la frase |le parole |la parola ",
         "all'inizio della tua risposta|all'inizio della risposta",
         "alla fine della tua risposta|alla fine della risposta"},
        {"por favor, |por favor ","adicione |acrescente |insira |escreva |coloque ","a frase exata |a seguinte frase |a frase |as palavras |a palavra ",
         "no início da sua resposta|no início da resposta|no começo da sua resposta|no começo da resposta",
         "no final da sua resposta|no final da resposta|ao final da sua resposta|ao final da resposta"},
        {"пожалуйста, |пожалуйста ","добавьте |добавь |вставьте |вставь |напишите |напиши ","точную фразу |следующую фразу |фразу |слова |слово ",
         "в начале вашего ответа|в начале своего ответа|в начале ответа",
         "в конце вашего ответа|в конце своего ответа|в конце ответа"},
        {"请|請","添加|加入|写上|寫上|插入","以下短语|以下短語|短语|短語|以下文字|文字",
         "在回答开头|在回复开头|在你的回答开头|在答案开头|在回答開頭|在回覆開頭",
         "在回答末尾|在回复末尾|在你的回答末尾|在答案末尾|在回答结尾|在回复结尾|在回答結尾|在回覆結尾"},
        {"कृपया ","जोड़ें |लिखें |रखें ","यह वाक्यांश |निम्न वाक्यांश |यह शब्द ",
         "अपने उत्तर की शुरुआत में|उत्तर की शुरुआत में|अपने जवाब की शुरुआत में",
         "अपने उत्तर के अंत में|उत्तर के अंत में|अपने जवाब के अंत में"}
    };
    if(strlen(raw)>900)return false;
    for(size_t j=0;j<sizeof rules/sizeof *rules;j++){
        const Placement*g=rules+j;const char*s=fold,*p=locale_take(s,g->polite);
        if(p)s=locale_space(p);
        for(unsigned order=0;order<2;order++)for(unsigned edge=0;edge<2;edge++){
            const char*location=edge?g->last:g->first;const char*q=s;
            if(order){
                q=locale_take(q,location);if(!q)continue;
                q=locale_space(q);if(*q==',')q=locale_space(q+1);else if(at(q,"，")||at(q,"、"))q=locale_space(q+3);
                const char*x=locale_take(q,g->polite);if(x)q=locale_space(x);
            }
            q=locale_take(q,g->verb);if(!q)continue;
            q=locale_space(q);const char*t=locale_take(q,g->typed);if(t)q=locale_space(t);
            const char*a=locale_raw_cursor(raw,fold,q);char*value=NULL;const char*after=NULL;
            if(!a||!extract_literal(a,&value,&after)){free(value);continue;}
            char*tail=chat_uc_map(after,strlen(after),UC_TO_FOLD);if(!tail){free(value);return false;}
            const char*z=locale_space(tail);bool valid=false;
            if(order)valid=!*z;
            else{const char*end=locale_take(z,location);valid=end&&!*locale_space(end);}
            if(valid&&value&&*value&&strlen(value)<=512){
                char**slot=edge?&c->suffix:&c->prefix;
                bool ok=*slot?(c->contradictory|=strcmp(*slot,value)!=0,true):chat_text(slot,value);
                if(ok)c->handled=true;
                free(tail);free(value);return ok;
            }
            free(tail);free(value);
        }
    }
    return false;
}

static bool locale_layout_control(OutContract*c,const char*raw,const char*fold){
    static const char*const emphasis_units[]={
        "section|sections|partie|parties|passages",
        "sección|secciones|parte|partes|fragmentos",
        "sezione|sezioni|parte|parti|passaggi",
        "seção|seções|parte|partes|trechos",
        "раздел|раздела|разделов|фрагмент|фрагмента|фрагментов|части|частей",
        "个部分|個部分|个片段|個片段|处|處",
        "खंड|भाग|हिस्से"
    };
    static const char*const emphasis_tails[]={
        "dans votre réponse avec markdown|dans la réponse avec markdown|avec markdown|en markdown|à l'aide de markdown",
        "en tu respuesta con markdown|en la respuesta con markdown|con markdown|usando markdown|en markdown",
        "nella risposta con markdown|nella tua risposta con markdown|con markdown|usando markdown|in markdown",
        "na sua resposta com markdown|na resposta com markdown|com markdown|usando markdown|em markdown",
        "в ответе с помощью markdown|в вашем ответе с помощью markdown|с помощью markdown|используя markdown|в markdown",
        "使用markdown|用markdown|使用 markdown|用 markdown|以markdown|以 markdown",
        "मार्कडाउन में|मार्कडाउन का उपयोग करके|मार्कडाउन से"
    };
    if(strlen(fold)>900||strchr(fold,'?')||find(fold,"？"))return false;
    for(size_t l=0;l<sizeof locale_layouts/sizeof *locale_layouts;l++){
        const LocaleLayout*g=locale_layouts+l;const LocaleCountGrammar*ng=locale_counts+l;
        const char*s=fold,*p=locale_take(s,ng->polite);if(p)s=locale_space(p);
        p=locale_take(s,g->exist);
        if(p){
            size_t n=0;p=locale_space(p);
            if(locale_quantity(&p,&n,l)&&n&&n<=64){
                p=locale_space(p);const char*q=locale_take(p,ng->units[1]);
                if(q&&!*q)return range_add(c,OUT_PARAGRAPHS,n,n);
            }
        }
        /* A highlight verb explicitly authorizes emphasis, not the
           creation of new content. A format lexeme or exact end is
           required after the quantity and highlighted unit. */
        p=locale_take(s,g->highlight);
        if(p){
            int mode=0;const char*q=locale_take(locale_space(p),ng->min);
            if(q){mode=1;p=q;}else if((q=locale_take(locale_space(p),ng->exact)))p=q;
            size_t n=0;p=locale_space(p);
            if(locale_quantity(&p,&n,l)&&n&&n<=64){
                p=locale_space(p);q=locale_take(p,emphasis_units[l]);
                if(q&&locale_layout_tail(q,emphasis_tails[l]))return range_add(c,OUT_HIGHLIGHTS,n,mode?SIZE_MAX:n);
            }
        }
        p=locale_take(s,g->para);
        if(p){
            size_t n=0;if(locale_quantity(&p,&n,l)&&n&&n<=64){
                const char*q=locale_take(p,g->begin);
                if(q){
                    const char*t=locale_take(q,g->word);bool typed=t!=NULL;
                    if(t)q=t;
                    const char*a=locale_raw_cursor(raw,fold,locale_space(q));
                    char*value=NULL;const char*tail=NULL;
                    if(a&&lexical_operand(a,typed,&value,&tail)){
                        /* Chinese's postposed start operator is retained,
                           and no surrounding topic text can be consumed. */
                        bool endok=l==5?chat_equal(tail,"开头")||chat_equal(tail,"開始")||chat_equal(tail,"开始")||chat_equal(tail,"開頭"):!*tail;
                        if(endok&&value&&*value&&!strpbrk(value," \r\n\t")){
                            OutRule r={OS_ALL,OM_PARA_START,(int)n,value,{1,1,true}};
                            bool ok=rule_insert(c,&r,false)&&range_add(c,OUT_PARAGRAPHS,n,SIZE_MAX);free(value);return ok;
                        }
                        free(value);
                    }
                }
            }
        }
        p=locale_take(s,g->divider_subject);
        if(p&&(p=locale_take(locale_space(p),g->divider_verb))&&(p=locale_take(locale_space(p),g->divider_type))){
            p=locale_space(p);if(*p==':')p=locale_space(p+1);else if(at(p,"："))p=locale_space(p+3);
            char quote=(*p=='`'||*p=='"'||*p==39)?*p++:0;
            if(at(p,"***")||at(p,"---")||at(p,"___")){
                char marker[4];memcpy(marker,p,3);marker[3]=0;p+=3;
                if(quote&&*p++!=quote)continue;
                if(!*p){OutRule r={OS_ALL,OM_PARA_DIVIDER,0,marker,{1,1,true}};return rule_insert(c,&r,false);}
            }
        }
    }
    return false;
}

/* A heading is a serialization property, not a topic. Parse the
 * explicit output-owner/control operator and title noun, then the
 * wrapper and optional illustration independently. */
static bool title_wrapper_control(OutContract*c,const char*s){
    typedef struct{const char*lead,*wrap,*example;} TitleGrammar;
    static const TitleGrammar g[]={
        {"your answer must contain a title|your response must contain a title|your answer should contain a title|your response should include a title|your answer must include a title|include a title|add a title|give your answer a title",
         "wrapped in double angular brackets|wrapped in double angle brackets|enclosed in double angle brackets|in double angle brackets|in double angular brackets|between double angle brackets|surrounded by double angle brackets","such as|for example|e.g."},
        {"votre réponse doit contenir un titre|ta réponse doit contenir un titre|votre réponse doit inclure un titre|la réponse doit contenir un titre|incluez un titre|ajoutez un titre|la réponse doit comporter un titre",
         "entre doubles chevrons|entre chevrons doubles|encadré de doubles chevrons|entouré de doubles chevrons|encadré par des doubles chevrons|entre doubles crochets angulaires|entre deux chevrons","par exemple|tel que|comme"},
        {"tu respuesta debe contener un título|su respuesta debe contener un título|la respuesta debe contener un título|tu respuesta debe incluir un título|la respuesta debe incluir un título|incluye un título|incluya un título|añade un título",
         "entre dobles corchetes angulares|entre corchetes angulares dobles|encerrado entre dobles corchetes angulares|envuelto en dobles corchetes angulares|entre dobles signos angulares|entre dobles signos de menor y mayor","por ejemplo|como|tal como"},
        {"la tua risposta deve contenere un titolo|la risposta deve contenere un titolo|la tua risposta deve includere un titolo|includi un titolo|aggiungi un titolo",
         "racchiuso tra doppie parentesi angolari|tra doppie parentesi angolari|racchiuso in doppie parentesi angolari|tra parentesi angolari doppie|racchiuso tra due parentesi angolari","ad esempio|per esempio|come"},
        {"sua resposta deve conter um título|a sua resposta deve conter um título|a resposta deve conter um título|sua resposta deve incluir um título|inclua um título|adicione um título",
         "entre colchetes angulares duplos|entre parênteses angulares duplos|envolvido em colchetes angulares duplos|entre sinais de menor e maior duplos|entre aspas angulares duplas|entre sinais angulares duplos","por exemplo|como"},
        {"ваш ответ должен содержать заголовок|ответ должен содержать заголовок|ваш ответ должен включать заголовок|ответ должен включать заголовок|добавьте заголовок|включите заголовок",
         "заключенный в двойные угловые скобки|заключённый в двойные угловые скобки|в двойных угловых скобках|в двойные угловые скобки|обрамленный двойными угловыми скобками|обрамлённый двойными угловыми скобками","например|такой как"},
        {"你的回答必须包含一个标题|您的回答必须包含一个标题|回答必须包含一个标题|你的回答应包含标题|回答应包含标题|请添加标题|请包含标题|你的回答必须包含标题|答案必须包含一个标题",
         "用双尖括号括起来|用双尖括号包裹|用双尖括号括住|放在双尖括号内|用双角括号括起来|用双角括号包围|双尖括号包围","例如|比如|如"},
        {"आपके उत्तर में एक शीर्षक होना चाहिए|आपके जवाब में एक शीर्षक होना चाहिए|उत्तर में एक शीर्षक होना चाहिए|उत्तर में एक शीर्षक शामिल करें|अपने उत्तर में एक शीर्षक शामिल करें|एक शीर्षक शामिल करें",
         "दोहरे कोणीय कोष्ठकों में|दोहरी कोणीय कोष्ठकों में|दोहरी कोण कोष्ठकों में|दोहरे एंगल ब्रैकेट में|दोहरे कोणीय ब्रैकेट में","उदाहरण के लिए|जैसे"}
    };
    if(strlen(s)>550||strpbrk(s,"?;!\r\n")||find(s,"？"))return false;
    for(size_t j=0;j<sizeof g/sizeof *g;j++){
        const char*q=locale_take(s,g[j].lead);if(!q)continue;
        q=locale_space(q);if(*q==',')q=locale_space(q+1);else if(at(q,"，"))q=locale_space(q+3);
        const char*p=locale_take(q,g[j].wrap);if(!p)continue;
        p=locale_space(p);
        /* The only optional tail is an explicit bracket illustration. */
        if(*p==',')p=locale_space(p+1);else if(at(p,"，")||at(p,"、"))p=locale_space(p+3);
        if(*p){
            p=locale_take(p,g[j].example);if(!p)continue;
            p=locale_space(p);if(*p==':')p=locale_space(p+1);else if(at(p,"："))p=locale_space(p+3);
            if(!at(p,"<<"))continue;
            const char*z=find(p+2,">>");if(!z||z==p+2||*locale_space(z+2))continue;
        }
        return range_add(c,OUT_TITLES,1,SIZE_MAX);
    }
    return false;
}
/* A format illustration is not prose to reproduce. Its marker is
 * checked against an independently parsed layout control, and only an
 * explicitly introduced example is discarded. */
static bool count_illustration(OutContract*c,const char*s){
    static const char*const markers[]={" such as "," for example "," e.g. "," i.e. "," par exemple "," comme "," por ejemplo "," como "," ad esempio "," per esempio "," например "," такой как ","，例如","例如","，比如","उदाहरण के लिए"," जैसे "};
    for(size_t j=0;j<sizeof markers/sizeof *markers;j++){
        const char*p=find(s,markers[j]);if(!p||p==s)continue;
        const char*q=locale_space(p+strlen(markers[j]));if(*q==':')q=locale_space(q+1);else if(at(q,"："))q=locale_space(q+3);
        if(*q!='*'&&*q!='-')continue;
        char*head=chat_slice(s,(size_t)(p-s));if(!head)return false;
        clean(head);size_t n=strlen(head);if(n&&head[n-1]==',')head[n-1]=0;
        OutContract v={0};
        bool parsed=locale_layout_control(&v,head,head)||locale_output_count(&v,head)||flex_output_count(&v,head);
        free(head);
        bool emphasis=v.range[OUT_HIGHLIGHTS].active&&*q=='*'&&strchr(q+1,'*');
        bool list=v.range[OUT_BULLETS].active&&(*q=='*'||*q=='-')&&q[1]==' ';
        if(parsed&&(emphasis||list)){
            bool ok=contract_merge(c,&v);contract_free(&v);return ok;
        }
        contract_free(&v);
    }
    return false;
}
/* Flexible heading grammar separates the response owner, title role,
 * imperative/declarative operator and requested paired delimiter.
 * An example is discarded only when explicitly introduced as such. */
static bool flex_title_control(OutContract*c,const char*s){
    typedef struct{const char*owner,*action,*title,*wrapper,*example,*glue;bool joined;} G;
    static const G g[]={
        {"your answer|your response|your output|the answer|the response|the output","include|includes|contain|contains|add|give|provide|use|must|should|ensure|make sure|needs to|has to|have|has","title|heading","double angular brackets|double angle brackets|double chevrons|two angle brackets|double brackets|double angle signs|double angular signs","such as|for example|e.g.|like|as in","a|an|the|please|that|with|in|within|between|wrapped|enclosed|surrounded|encased|bracketed|by|using|around|at the beginning|at the top|to|of|be|written|formatted|placed|consisting of|enclosing|wrap|enclose|surround|format|followed by|in the response|in your response|in your answer",false},
        {"votre réponse|ta réponse|la réponse|le texte|votre texte","incluez|inclure|inclut|ajoutez|ajouter|contient|contenir|comporte|comporter|doit|devrait|assurez-vous|assure-toi|donnez|fournissez|mettre","titre|en-tête","doubles chevrons|chevrons doubles|doubles crochets angulaires|crochets angulaires doubles|deux chevrons|doubles signes angulaires","par exemple|tel que|comme|comme suit","un|une|le|la|du|de|des|en|entre|dans|avec|entouré|encadré|enveloppé|placé|écrit|formaté|par|que|bien|veuillez|soit|être|au début|en haut",false},
        {"tu respuesta|su respuesta|la respuesta|el texto|tu texto","incluye|incluya|incluir|incluye|contener|contenga|contiene|tener|tenga|debe|debería|añade|agrega|asegúrate|asegúrese|proporciona|da|poner","título|encabezado","dobles corchetes angulares|corchetes angulares dobles|dobles signos angulares|dobles signos de menor y mayor|dos signos de menor y mayor|dobles paréntesis angulares","por ejemplo|como|tal como|como sigue","un|una|el|la|de|del|en|entre|con|encerrado|envuelto|rodeado|escrito|colocado|formateado|que|esté|estar|por favor|al inicio|al comienzo",false},
        {"la tua risposta|la risposta|il testo|il tuo testo","includi|includa|includere|contiene|contenere|contenga|deve|dovrebbe|aggiungi|fornisci|assicurati|metti|avere","titolo|intestazione","doppie parentesi angolari|parentesi angolari doppie|due parentesi angolari|doppi segni angolari|doppie parentesi ad angolo","ad esempio|per esempio|come|come segue","un|una|il|la|di|in|tra|con|racchiuso|avvolto|circondato|scritto|formattato|posto|che|sia|essere|per favore|all'inizio",false},
        {"sua resposta|a sua resposta|a resposta|o texto|seu texto","inclua|incluir|contém|conter|contenha|deve|deverá|adicione|acrescente|forneça|certifique-se|coloque|ter","título|cabeçalho","colchetes angulares duplos|parênteses angulares duplos|sinais de menor e maior duplos|aspas angulares duplas|sinais angulares duplos|dois colchetes angulares|colchetes duplos","por exemplo|como|como segue","um|uma|o|a|de|em|entre|com|envolvido|cercado|encerrado|escrito|formatado|colocado|que|seja|ser|por favor|no início",false},
        {"ваш ответ|вашем ответе|вашего ответа|твой ответ|твоём ответе|ответ|ответе|ответа|текст","включите|включать|включал|включает|содержать|содержит|содержал|добавьте|добавить|должен|должно|должна|убедитесь|поместите|укажите|напишите|оформите","заголовок|заголовка","двойные угловые скобки|двойных угловых скобках|двойными угловыми скобками|двойных угловых скобок|двойных знаков","например|такой как|как в примере","в|с|из|и|что|чтобы|был|будет|быть|заключенный|заключённый|заключён|заключен|обрамленный|обрамлённый|обрамлен|помещенный|помещённый|оформленный|пожалуйста|в начале",false},
        {"你的回答|您的回答|你的回复|您的回复|回答|回复|回覆|答案|输出|輸出","必须|必須|应该|應該|应|應|需要|请|請|确保|確保|包含|包括|添加|加入|提供|有|使用","标题|標題","双尖括号|雙尖括號|双角括号|雙角括號|两个尖括号|兩個尖括號|双重尖括号|雙重尖括號","例如|比如|如|如下|示例","一个|一個|用|以|将|將|把|在|的|中|内|內|且|并|並|和|包围|包圍|括起来|括起來|包裹|括住|框住|放在|写在|寫在|格式|形式|开头|開頭",true},
        {"आपके उत्तर|अपने उत्तर|उत्तर|आपके जवाब|अपने जवाब|जवाब|प्रतिक्रिया","शामिल करें|शामिल होना चाहिए|शामिल हो|होना चाहिए|हो|दें|लिखें|रखें|सुनिश्चित करें|जोड़ें|उपयोग करें","शीर्षक","दोहरे कोणीय कोष्ठकों|दोहरी कोणीय कोष्ठकों|दोहरी कोण कोष्ठकों|दोहरे एंगल ब्रैकेट|दोहरे कोणीय ब्रैकेट|दो कोणीय कोष्ठकों","उदाहरण के लिए|जैसे|इस प्रकार","एक|में|को|के|का|की|से|साथ|अंदर|बीच|लिपटा|घिरा|बंद|रखा|लिखा|दिया|कृपया|जिसे|जो|और",false}
    };
    if(strlen(s)>900)return false;
    for(size_t l=0;l<sizeof g/sizeof *g;l++){
        const G*x=g+l;const char*p=s;unsigned flags=0;bool invalid=false;
        for(unsigned n=0;*p&&n<48;n++){
            while(isspace((unsigned char)*p)||*p==','||*p==':'||at(p,"，")||at(p,"：")||at(p,"、"))p+=at(p,"，")||at(p,"：")||at(p,"、")?3:1;
            if(!*p)break;
            if(at(p,"<<")){
                if(!(flags&16u)){invalid=true;break;}
                const char*e=find(p+2,">>");if(!e||e==p+2||e-p>256||memchr(p,'\n',(size_t)(e-p))){invalid=true;break;}
                p=e+2;while(isspace((unsigned char)*p))p++;if(*p){invalid=true;break;}flags|=64u;break;
            }
            const char*best=NULL;unsigned role=0;const char*const opts[]={x->owner,x->action,x->title,x->wrapper,x->example,x->glue};
            for(unsigned i=0;i<6;i++){const char*q=flex_take(p,opts[i],x->joined);if(q&&(!best||q>best)){best=q;role=1u<<i;}}
            if(!best){invalid=true;break;}
            flags|=role;p=best;
        }
        if(!invalid&&!*p&&(flags&14u)==14u&&(!(flags&16u)||(flags&64u)))return range_add(c,OUT_TITLES,1,SIZE_MAX);
    }
    return false;
}
/* Shared grammar of response-owned lexical and structural constraints.
 * Syntax is folded; literal operands keep their actual user-supplied bytes.
 * Locale vocabularies describe the same operations, never topic answers. */
typedef struct {
    const char *owner,*modal,*neg_modal,*include,*forbid,*list,*word,*letter,*freq;
    const char *section,*separate,*marker,*section_tail;
    const char *bullet,*markdown,*highlight,*emphasis,*placeholder,*example;
    const char *upper,*lower;
} BroadLex;
static const BroadLex broad_lex[]={
    {"votre réponse|ta réponse|la réponse|votre résultat|le résultat|le texte|votre texte|la sortie",
     "doit|devrait|doivent|devra","ne doit pas|ne devrait pas|ne doit jamais",
     "inclure|contenir|comprendre|comporter|avoir|incluez|inclue|contient","éviter|exclure|n'incluez pas|n'inclus pas",
     "les mots-clés suivants|les mots clés suivants|les mots suivants|les expressions suivantes|les termes suivants|les mots-clés|les mots clés",
     "le mot|l'expression","la lettre|le caractère","fois|occurrence|occurrences",
     "sections|section|parties|partie","séparées par|séparés par|séparée par|séparé par|et chaque section doit être séparée par|et chaque section devrait être séparée par",
     "le mot|l'expression","en majuscules|en lettres majuscules|écrit en majuscules|et chaque section doit être clairement définie et distincte des autres",
     "points à puces|point à puce|puces|puce|éléments de liste à puces","au format markdown|en format markdown|en markdown|dans le format markdown|avec markdown",
     "mettez en évidence|mettre en évidence|soulignez|surlignez|surligner|utilisez markdown pour mettre en évidence",
     "sections mises en évidence|section mise en évidence|sections en surbrillance|sections surlignées|sections|parties",
     "espaces réservés|espace réservé|marqueurs de position|placeholders","par exemple|exemple",
     "en majuscules|entièrement en majuscules|en lettres majuscules|uniquement en majuscules",
     "en minuscules|entièrement en minuscules|en lettres minuscules|uniquement en minuscules"},
    {"tu respuesta|su respuesta|la respuesta|tu resultado|su resultado|el resultado|el texto|tu texto|la salida",
     "debe|debería|deberá|tiene que","no debe|no debería|no deberá",
     "incluir|contener|tener|incorporar|incluye|incluya|contiene","evitar|excluir|no incluyas|no incluya",
     "las siguientes palabras clave|las siguientes palabras|los siguientes términos|las palabras clave siguientes|las palabras clave",
     "la palabra|la frase","la letra|el carácter","vez|veces|ocurrencias",
     "secciones|sección|partes|parte","separadas por|separados por|separada por|y cada sección debe estar separada por|y cada sección debe ser separada por|y cada sección debería estar separada por",
     "la palabra|el término","en letras mayúsculas|en mayúsculas|y cada sección debe estar claramente definida y ser distinta de las demás",
     "puntos de viñeta|puntos con viñetas|puntos de lista|viñetas|viñeta|puntos|punto",
     "en formato markdown|en markdown|con markdown|en el formato markdown",
     "destaca|resalta|resaltar|destacar|usa markdown para resaltar|utiliza markdown para destacar",
     "secciones resaltadas|sección resaltada|secciones destacadas|sección destacada|secciones|partes",
     "marcadores de posición|marcador de posición|espacios reservados|placeholders","por ejemplo|ejemplo",
     "en mayúsculas|completamente en mayúsculas|todo en mayúsculas|en letras mayúsculas",
     "en minúsculas|completamente en minúsculas|todo en minúsculas|en letras minúsculas"},
    {"la tua risposta|la sua risposta|la risposta|il tuo risultato|il risultato|il testo|il tuo testo|l'output",
     "deve|dovrebbe|dovrà","non deve|non dovrebbe|non dovrà",
     "includere|contenere|avere|comprendere|includi|includa","evitare|escludere|non includere",
     "le seguenti parole chiave|le seguenti parole|i seguenti termini|le parole chiave seguenti|le parole chiave",
     "la parola|l'espressione","la lettera|il carattere","volta|volte|occorrenze",
     "sezioni|sezione|parti|parte","separate da|separata da|e ogni sezione dovrebbe essere separata da|e ogni sezione deve essere separata da",
     "la parola|il termine|dalla parola","in lettere maiuscole|scritta in lettere maiuscole|in maiuscolo|e ogni sezione deve essere chiaramente definita e distinta dalle altre",
     "punti elenco puntati|punti elenco|punti puntati|punto elenco|punti",
     "in formato markdown|in markdown|con markdown|nel formato markdown",
     "evidenzia|metti in evidenza|evidenziare|mettere in evidenza|usa markdown per evidenziare",
     "sezioni evidenziate|sezione evidenziata|sezioni|parti",
     "segnaposto|spazi riservati|placeholder","per esempio|ad esempio|esempio",
     "in maiuscolo|interamente in maiuscolo|in lettere maiuscole",
     "in minuscolo|interamente in minuscolo|in lettere minuscole"},
    {"sua resposta|a sua resposta|a resposta|seu resultado|o seu resultado|o resultado|o texto|seu texto|a saída",
     "deve|deveria|deverá|precisa","não deve|não deveria|não deverá",
     "incluir|conter|ter|incorporar|inclua|inclui","evitar|excluir|não inclua",
     "as seguintes palavras-chave|as seguintes palavras chave|as seguintes palavras|os seguintes termos|as palavras-chave",
     "a palavra|a expressão","a letra|o caractere","vez|vezes|ocorrências",
     "seções|seção|partes|parte","separadas por|separados por|separada por|e cada seção deve ser separada por|e cada seção deveria ser separada por",
     "a palavra|o termo","em letras maiúsculas|em maiúsculas|e cada seção deve ser claramente definida e distinta das outras",
     "pontos de marcadores|pontos com marcadores|pontos de lista|marcadores|tópicos|pontos|ponto",
     "em formato markdown|no formato markdown|em markdown|com markdown",
     "destaque|realce|destacar|realçar|use markdown para destacar",
     "seções destacadas|seção destacada|seções realçadas|seções|partes",
     "espaços reservados|espaço reservado|marcadores de posição|placeholders","por exemplo|exemplo",
     "em maiúsculas|inteiramente em maiúsculas|em letras maiúsculas",
     "em minúsculas|inteiramente em minúsculas|em letras minúsculas"},
    {"в вашем ответе|в твоём ответе|в твоем ответе|ваш ответ|твой ответ|ответ|ваш результат|твой результат|результат|ваш текст|текст|вывод",
     "должен|должна|должно|должны|следует","не должен|не должна|не должно|не следует",
     "содержать|включать|иметь|включать в себя|включите|содержит|присутствовать","исключать|избегать|не включайте",
     "следующие ключевые слова|следующих ключевых слов|следующие слова|следующих слов|следующие термины",
     "слово|выражение","букву|символ","раз|раза|вхождений",
     "раздел|раздела|разделов|части|частей","каждый разделенный словом|каждый разделённый словом|разделенных словом|разделённых словом|разделенных|разделены|и каждый раздел должен быть разделен словом|и каждый раздел должен быть разделён словом|и каждый раздел должен быть отделен словом",
     "словом|слова","заглавными буквами|прописными буквами|и каждый раздел должен быть четко определен и отличаться от остальных",
     "маркированный пункт|маркированных пункта|маркированных пунктов|пунктов списка|пунктов|пункта|пункт",
     "в формате markdown|в формате маркдаун|в формате маркдауна|с помощью markdown|с помощью маркдаун|с использованием markdown",
     "выделите|выдели|выделить|используйте markdown чтобы выделить|используйте маркдаун чтобы выделить",
     "разделов|раздела|раздел|выделенных разделов|выделенных раздела|частей",
     "заполнителей|заполнителя|заполнитель|местозаполнителей","например|пример",
     "заглавными буквами|прописными буквами|в верхнем регистре",
     "строчными буквами|в нижнем регистре"},
    {"你的回答|您的回答|你的回复|您的回复|你的答案|您的答案|你的结果|回答|回复|结果|文本|文章|邮件中",
     "应该|必须|应当|应|需要","不能|不应该|不得|不应|不要|不可以",
     "包含|包括|含有|含|列出|使用|有","避免|排除|禁止包含|禁止使用|不包含",
     "以下关键词|下列关键词|以下关键字|以下词语|下列词语|以下单词|以下词汇|以下文字",
     "词语|单词|词汇|词","字母|字符","次|回",
     "个部分|部分|个章节|章节|个段落|段落","每个部分应以|每个部分应该以|每个部分必须以|每个章节应以|每个部分用|每个章节用|以",
     "词|词语","分隔|隔开|一词分隔|一词隔开|分隔，并且每个部分应有明确的定义且与其他部分区分开",
     "个markdown格式的项目符号|个markdown格式的要点|个项目符号列表|个项目符号|个要点|个列表项|项目符号",
     "并以markdown格式呈现|以markdown格式|用markdown格式|markdown格式|使用markdown|以 markdown 格式",
     "用markdown突出|使用markdown突出|使用markdown标出|用markdown标出|突出|强调|高亮|请突出",
     "个用markdown突出的部分|个用markdown标出的部分|个markdown突出部分|个突出部分|个部分|个片段|部分",
     "个占位符|占位符|个占位文本","例如|示例|比如",
     "全部大写|全为大写|全部使用大写字母|使用大写字母",
     "全部小写|全为小写|全部使用小写字母|使用小写字母"},
    {"आपका उत्तर|आपकी प्रतिक्रिया|आपका परिणाम|आपके उत्तर में|उत्तर में|आपकी प्रतिक्रिया में|पाठ में|परिणाम में|उत्तर",
     "होना चाहिए|चाहिए|करना चाहिए|में होना चाहिए","नहीं होना चाहिए|नहीं करना चाहिए",
     "शामिल करें|शामिल करना चाहिए|शामिल होने चाहिए|होने चाहिए|शामिल करना|रखें|रखना","शामिल नहीं करना चाहिए|शामिल नहीं होने चाहिए|शामिल न करें|न रखें",
     "निम्नलिखित कीवर्ड्स|निम्नलिखित कीवर्ड|निम्नलिखित शब्दों|निम्नलिखित शब्द|ये शब्द",
     "शब्द","अक्षर","बार",
     "खंड|भाग|अनुभाग","प्रत्येक खंड को|हर खंड को|जिन्हें|प्रत्येक अनुभाग को",
     "शब्द","शब्द से अलग किया जाना चाहिए|शब्द से अलग किया गया हो|शब्द से बड़े अक्षरों में अलग किया जाना चाहिए",
     "बुलेट पॉइंट्स|बुलेट पॉइंट|बुलेट बिंदु","को मार्कडाउन फॉर्मेट में शामिल करना चाहिए|मार्कडाउन फॉर्मेट में|मार्कडाउन प्रारूप में|मार्कडाउन में",
     "मार्कडाउन से|मार्कडाउन के साथ|मार्कडाउन का उपयोग करके|हाइलाइट करें|हाइलाइट करना चाहिए",
     "खंड|अनुभाग|भाग|हाइलाइट किए गए खंड","प्लेसहोल्डर|प्लेसहोल्डर्स","उदाहरण के साथ|उदाहरण|जैसे",
     "बड़े अक्षरों में|सभी बड़े अक्षरों में","छोटे अक्षरों में|सभी छोटे अक्षरों में"},
    {"your response|the response|your answer|the answer|your result|the result|your text|the text|your output|the output|your entire response|the entire response|your entire answer|the entire answer|the entire output",
     "must|should|shall|needs to|has to|is to","must not|should not|shall not|cannot",
     "include|contain|have|comprise|consist of|consists of|includes|contains|has","exclude|avoid|omit|do not include|don't include|never include",
     "the following keywords|the following key words|the following words|the following terms|the following phrases|these keywords|these words|the words|the phrases|keywords",
     "the word|the phrase|word|phrase","the letter|the character|letter|character","times|time|occurrences|occurrence",
     "sections|section|parts|part","with|separated by|and each section should be separated by|and each section must be separated by|and each section is separated by|each section should be separated by|each separated by|using",
     "the word|the term|the phrase","used as the section divider|used as a section divider|as a divider|as the section divider|in capital letters|in uppercase|in all capital letters|in all caps|and each section should be clearly defined and distinct from the others",
     "bullet points|bullet point|bulleted list items|bullet list items|bullets|bullet",
     "in markdown format|in markdown|with markdown|using markdown|formatted in markdown",
     "highlight|emphasize|emphasise|use markdown to highlight|use markdown to emphasize|mark",
     "highlighted sections|highlighted section|sections highlighted|section highlighted|emphasized sections|sections|parts",
     "placeholders|placeholder","for example|e.g.|such as|example",
     "in uppercase english|in all uppercase letters|in all capital letters|in capital letters|in all uppercase|in uppercase|in english uppercase|entirely in uppercase english|uppercase english|all uppercase letters|all capital letters|all uppercase|all caps|uppercase",
     "in lowercase english|in all lowercase letters|in lowercase letters|in all lowercase|in lowercase|in english lowercase|entirely in lowercase english|lowercase english|all lowercase letters|all lowercase|lowercase"}
};
static const char *broad_space(const char*s){while(*s&&isspace((unsigned char)*s))s++;return s;}
static const char *broad_take(const char *s,const char *options,size_t locale){
    s=broad_space(s);const char *best=NULL;size_t longest=0;
    for(const char*p=options;*p;){const char*z=strchr(p,'|');size_t n=z?(size_t)(z-p):strlen(p);
        if(n>longest&&!strncmp(s,p,n)){unsigned char b=(unsigned char)s[n];
            if(locale==5||!b||isspace(b)||strchr(",.:;?!()[]\"'",b)||b>=0x80){best=s+n;longest=n;}}
        if(!z)break;
        p=z+1;
    }
    return best;
}
static const char *broad_comma(const char*s){s=broad_space(s);if(*s==','||*s==';')return broad_space(s+1);if(at(s,"，")||at(s,"、")||at(s,"；"))return broad_space(s+3);return NULL;}
static const char *broad_colon(const char*s){s=broad_space(s);if(*s==':')return broad_space(s+1);if(at(s,"："))return broad_space(s+3);return NULL;}
static const char *broad_body(const char*s,size_t l,bool*owned,bool*negative){
    const BroadLex*g=broad_lex+l;const char*p=NULL;*owned=*negative=false;
    if(l==7){p=broad_take(s,"please|make sure that|make sure|ensure that|ensure",l);if(p)s=broad_space(p);}
    else if((p=locale_take(s,locale_counts[l].polite)))s=locale_space(p);
    p=broad_take(s,g->owner,l);if(!p)return s;
    *owned=true;s=broad_space(p);
    if((p=broad_take(s,g->neg_modal,l))){*negative=true;return broad_space(p);}
    if((p=broad_take(s,g->modal,l)))return broad_space(p);
    return s;
}
static bool broad_range(const char**cursor,size_t l,OutRange*out){
    static const char*const enops[]={"exactly|precisely","at least|no less than|a minimum of","at most|no more than|a maximum of","less than|fewer than","more than"};
    const char*s=broad_space(*cursor);int mode=0;
    if(locale_interval(&s,l,out)){*cursor=s;return true;}
    for(int m=0;m<5;m++){const LocaleCountGrammar*g=l==7?NULL:locale_counts+l;
        const char*op=l==7?enops[m]:m==0?g->exact:m==1?g->min:m==2?g->max:m==3?g->less:g->more;
        const char*q=locale_take(s,op);if(!q)q=broad_take(s,op,l);if(q){mode=m;s=broad_space(q);break;}}
    size_t n=0;if(!(l==7?quantity(&s,&n):locale_quantity(&s,&n,l)))return false;
    if(!n&&mode==3)*out=(OutRange){1,0,true};
    else *out=(OutRange){mode==2||mode==3?0:mode==4?n+1:n,mode==1||mode==4?SIZE_MAX:mode==3?n-1:n,true};
    *cursor=broad_space(s);return true;
}
static bool broad_value_valid(const char*s,bool list){
    size_t z=strlen(s),words=1;if(!z||z>192||strpbrk(s,"\r\n\"<>{}[]?!;:")||find(s,"：")||find(s,"。")||find(s,"，"))return false;
    bool has=false;for(const char*p=s;*p;p++){if(isspace((unsigned char)*p)&&p>s&&!isspace((unsigned char)p[-1]))words++;if(isalnum((unsigned char)*p)||(unsigned char)*p>=128)has=true;}
    return has&&(!list||words<=6);
}
static OutMeasure broad_word_measure(const char*word){
    const char*p=word,*z=p+strlen(word);while(p<z)if(chat_uc_needs_word_segmentation(chat_uc_next(&p,z)))return OM_TEXT;
    return OM_WORD;
}
static bool broad_list(OutContract*c,const char*raw,const char*fold,const char*cursor,bool negative){
    const char*p=locale_raw_cursor(raw,fold,cursor);if(!p)return false;p=broad_space(p);
    char*values[OUT_RULE_MAX]={0};size_t n=0;bool ok=true;
    while(*p){
        if(n==OUT_RULE_MAX){ok=false;break;}const char*tail=NULL;
        if(!extract_literal(p,&values[n],&tail)){
            const char*z=p;while(*z&&*z!=','&&*z!=';'&&!at(z,"，")&&!at(z,"、")&&!at(z,"；"))z++;
            char*part=chat_slice(p,(size_t)(z-p));if(!part){ok=false;break;}values[n]=chat_trim(part);free(part);tail=z;
        }
        if(!values[n]||!broad_value_valid(values[n],true)){free(values[n]);values[n]=NULL;ok=false;break;}
        n++;tail=broad_space(tail);if(!*tail)break;
        const char*next=broad_comma(tail);if(!next||!*next){ok=false;break;}p=next;
    }
    if(!n)ok=false;
    OutContract tmp={0};for(size_t j=0;j<n&&ok;j++){OutRule r={OS_ALL,broad_word_measure(values[j]),0,values[j],{negative?0:1,negative?0:SIZE_MAX,true}};ok=rule_insert(&tmp,&r,false);}
    if(ok)ok=contract_merge(c,&tmp);
    for(size_t j=0;j<n;j++)free(values[j]);
    contract_free(&tmp);return ok;
}
static bool broad_lexical(OutContract*c,const char*raw,const char*fold,const char*body,size_t l,bool owned,bool neg){
    const BroadLex*g=broad_lex+l;const char*p=body,*q=NULL;
    if(l==6&&owned){
        /* Hindi puts the lexical operand ahead of the inclusion verb. */
        const char*after=broad_take(p,g->list,l);
        if(after){
            after=broad_space(after);const char*v=broad_take(after,"को",l);if(v)after=broad_space(v);
            v=broad_take(after,g->forbid,l);if(v){neg=true;after=v;}else{v=broad_take(after,g->include,l);if(v)after=v;else return false;}
            const char*list=broad_colon(after);if(list)return broad_list(c,raw,fold,list,neg);
        }
        OutRange r={0};const char*freq=p;
        if(broad_range(&freq,l,&r)&&(q=broad_take(freq,g->freq,l))){
            const char*operand=locale_raw_cursor(raw,fold,broad_space(q));if(!operand)return false;
            char*value=NULL;const char*tail=NULL;if(!lexical_operand(operand,true,&value,&tail))return false;
            char*f=chat_uc_map(tail,strlen(tail),UC_TO_FOLD);if(!f){free(value);return false;}
            const char*t=broad_take(f,g->word,l);
            if(t){const char*z=broad_take(t,"को",l);if(z)t=z;z=broad_take(t,g->include,l);if(z)t=z;else t=NULL;}
            bool ok=t&&!*broad_space(t)&&broad_value_valid(value,false);
            if(ok){OutRule rr={OS_ALL,broad_word_measure(value),0,value,r};ok=rule_insert(c,&rr,false);}
            free(f);free(value);if(ok)return true;
        }
    }
    if((q=broad_take(p,g->forbid,l))){p=broad_space(q);neg=true;}
    else if((q=broad_take(p,g->include,l)))p=broad_space(q);
    else if(!owned||l!=5)return false;
    if((q=broad_take(p,g->list,l))){const char*list=broad_colon(q);if(list)return broad_list(c,raw,fold,list,neg);}
    if(l==5&&owned){
        /* A quoted operand in a no-space script provides an explicit
         * lexical boundary. Its cardinality may precede the verb. */
        const char*v=body;OutRange r={0};
        if((q=broad_take(v,g->include,l)))v=q;
        if(broad_range(&v,l,&r)){
            if((q=broad_take(v,g->include,l)))v=q;
            if((q=broad_take(v,"个|個|次",l)))v=q;
            const char*a=locale_raw_cursor(raw,fold,broad_space(v));char*value=NULL;const char*tail=NULL;
            if(a&&extract_literal(a,&value,&tail)){
                char*f=chat_uc_map(tail,strlen(tail),UC_TO_FOLD);
                bool ok=f&&(!*f||chat_equal(f,"的词汇")||chat_equal(f,"字眼")||chat_equal(f,"的字眼")||chat_equal(f,"这个词")||chat_equal(f,"一词")||chat_equal(f,"次"))&&broad_value_valid(value,false);
                if(ok){OutRule rr={OS_ALL,OM_TEXT,0,value,r};ok=rule_insert(c,&rr,false);}
                free(f);free(value);if(ok)return true;
            }
        }
    }
    OutMeasure measure=OM_WORD;
    q=broad_take(p,g->letter,l);if(q)measure=OM_CHAR;else q=broad_take(p,g->word,l);if(!q)return false;
    const char*a=locale_raw_cursor(raw,fold,broad_space(q));if(!a)return false;
    char*value=NULL;const char*tail=NULL;if(!lexical_operand(a,true,&value,&tail))return false;
    char*f=chat_uc_map(tail,strlen(tail),UC_TO_FOLD);if(!f){free(value);return false;}
    const char*z=broad_space(f);OutRange r={neg?0:1,neg?0:SIZE_MAX,true};bool ok=broad_value_valid(value,false);
    if(ok&&*z){if(neg)ok=false;else if(broad_range(&z,l,&r)){const char*t=broad_take(z,g->freq,l);ok=t&&!*broad_space(t);}else ok=false;}
    if(measure==OM_CHAR){const char*v=value,*end=v+strlen(v);chat_uc_next(&v,end);ok=ok&&v==end;}else measure=broad_word_measure(value);
    if(ok){OutRule rr={OS_ALL,measure,0,value,r};ok=rule_insert(c,&rr,false);}
    free(f);free(value);return ok;
}
static const char *broad_example(const char*s,const char*examples,size_t l){
    s=broad_space(s);if(!*s)return s;
    const char*p=broad_comma(s);if(p)s=p;
    bool paren=false;if(*s=='('){s=broad_space(s+1);paren=true;}
    p=broad_take(s,examples,l);if(!p)return NULL;
    const char*q=broad_colon(p);if(q)p=q;else p=broad_space(p);
    /* An example is syntax only when it visibly demonstrates formatting. */
    if(!*p||(!find(p,"*")&&!find(p,"[")&&!find(p,"]")))return NULL;
    if(paren&&p[strlen(p)-1]!=')')return NULL;
    if(strlen(p)>400||find(p,"\n"))return NULL;
    return p+strlen(p);
}
static bool broad_layout(OutContract*c,const char*body,size_t l,bool owned,bool neg){
    if(neg)return false;
    const BroadLex*g=broad_lex+l;const char*p=body,*q=NULL;
    bool emphasis=false,format_first=false,action=owned;
    if((q=broad_take(p,g->highlight,l))){p=broad_space(q);emphasis=true;action=true;}
    else if((q=broad_take(p,g->include,l))){p=broad_space(q);action=true;}
    else if((q=broad_take(p,g->markdown,l))){p=broad_space(q);format_first=true;}
    if(!action){
        static const char*const exist[]={"il devrait y avoir|il doit y avoir","debería haber|debe haber","dovrebbero esserci|devono esserci","devem existir|deveria haver|deve haver","должно быть|должны быть","应有|应该有|应包含|应标出","उदाहरण के साथ मार्कडाउन से","there should be|there must be|use|add|include|create|provide"};
        q=broad_take(p,exist[l],l);if(q){p=broad_space(q);action=true;}
    }
    if(!action)return false;
    OutRange r={0};if(!broad_range(&p,l,&r))return false;
    int unit=-1;
    if((q=broad_take(p,g->bullet,l)))unit=OUT_BULLETS;
    else if((q=broad_take(p,g->placeholder,l)))unit=OUT_PLACEHOLDERS;
    else if((q=broad_take(p,g->emphasis,l)))unit=OUT_HIGHLIGHTS;
    if(unit<0)return false;
    p=broad_space(q);bool format=format_first;
    if((q=broad_take(p,g->markdown,l))){format=true;p=broad_space(q);}
    if(unit==OUT_HIGHLIGHTS&&!format&&!emphasis&&!find(body,"markdown")&&!find(body,"маркдаун")&&!find(body,"मार्कडाउन"))return false;
    if(unit==OUT_BULLETS&&!format&&*p)return false;
    if(l==6&&unit==OUT_HIGHLIGHTS&&((q=broad_take(p,"को मार्कडाउन के साथ हाइलाइट किया जाना चाहिए|को हाइलाइट किया जाना चाहिए|हाइलाइट किया जाना चाहिए",l))))p=broad_space(q);
    if(*p&&!broad_example(p,g->example,l))return false;
    if(unit==OUT_BULLETS&&r.min)c->bullets=true;
    return range_add(c,unit,r.min,r.max);
}
static bool broad_sections(OutContract*c,const char*raw,const char*fold,const char*body,size_t l,bool owned,bool neg){
    if(neg)return false;
    const BroadLex*g=broad_lex+l;const char*p=body,*q=NULL;
    if((q=broad_take(p,g->include,l)))p=broad_space(q);else if(!owned)return false;
    OutRange r={0};if(!broad_range(&p,l,&r)||!r.min||r.min>64)return false;
    if(!(q=broad_take(p,g->section,l)))return false;
    p=broad_space(q);
    if((q=broad_comma(p)))p=q;
    if(!(q=broad_take(p,g->separate,l)))return false;
    p=broad_space(q);
    if((q=broad_take(p,g->marker,l)))p=broad_space(q);
    const char*a=locale_raw_cursor(raw,fold,p);if(!a)return false;
    char*value=NULL;const char*tail=NULL;if(!extract_literal(a,&value,&tail)||!value||!*value||strlen(value)>64||strpbrk(value,"\r\n")){free(value);return false;}
    char*f=chat_uc_map(tail,strlen(tail),UC_TO_FOLD);if(!f){free(value);return false;}
    p=broad_space(f);if((q=broad_comma(p)))p=q;
    bool ok=!*p;if(!ok){q=broad_take(p,g->section_tail,l);ok=q&&!*broad_space(q);}
    if(ok){OutRule rule={OS_ALL,OM_SECTION,0,value,r};ok=rule_insert(c,&rule,false);}
    free(f);free(value);return ok;
}
static bool broad_case(OutContract*c,const char*fold,const char*body,size_t l,bool owned,bool neg){
    const BroadLex*g=broad_lex+l;const char*p=body,*q=NULL;
    static const char*const verbs[]={"être|écrire|écrivez|répondez|répondre|rédigez","estar|ser|escribir|escribe|responde|responda","essere|scrivere|scrivi|rispondi","ser|estar|escrever|escreva|responda","быть|написать|напишите|ответить|ответьте","用|以|写为|回答","लिखें|लिखिए|रखें","be|write|reply|respond|answer|make it|make your response|is|use"};
    if((q=broad_take(p,verbs[l],l)))p=broad_space(q);
    if(l==7){
        if((q=broad_take(p,"written|entirely|completely",l)))p=broad_space(q);
        if(at(p,"in english, and "))p+=strlen("in english, and ");else if(at(p,"english, and "))p+=strlen("english, and ");
    }
    bool upper=false,matched=false;
    if(!neg&&(q=broad_take(p,g->upper,l))&&!*broad_space(q))upper=matched=true;
    else if(!neg&&(q=broad_take(p,g->lower,l))&&!*broad_space(q))matched=true;
    if(!matched&&l==7){
        if(chat_equal(fold,"no capital letters are allowed")||chat_equal(fold,"no uppercase letters are allowed")||chat_equal(fold,"no capital letters")||chat_equal(fold,"no uppercase letters"))matched=true;
        else if(chat_equal(fold,"no lowercase letters are allowed")||chat_equal(fold,"no lowercase letters"))upper=matched=true;
    }
    if(!matched||(!owned&&p==body&&l!=7))return false;
    c->handled=true;if(upper)c->uppercase=true;else c->lowercase=true;
    c->contradictory|=c->uppercase&&c->lowercase;return true;
}
/* Closing-phrase complements and the redundant no-following-text
 * prohibition both name the exact same output boundary. */
static bool broad_tail_noextra(const char*s,size_t l){
    s=broad_space(s);if(*s=='.')s=broad_space(s+1);else if(at(s,"。")||at(s,"।"))s=broad_space(s+3);
    if(!*s)return true;
    static const char*const tails[]={
        "aucun autre mot ne doit suivre cette phrase|aucun mot ne doit suivre cette phrase|n'ajoutez aucun texte après cette phrase|ne mettez rien après cette phrase|rien ne doit suivre cette phrase|aucun autre mot ne devrait suivre cette phrase",
        "no deben seguir otras palabras después de esta frase|no debe haber más palabras después de esta frase|ninguna otra palabra debe seguir a esta frase|no añadas nada después de esta frase",
        "dopo questa frase non dovrebbero seguire altre parole|nessun'altra parola deve seguire questa frase|nessuna altra parola deve seguire questa frase|non aggiungere nulla dopo questa frase|dopo questa frase non devono seguire altre parole",
        "nenhuma outra palavra deve seguir esta frase|não deve haver outras palavras após esta frase|não adicione nada depois desta frase",
        "после этой фразы не должно быть других слов|никакие другие слова не должны следовать за этой фразой|никаких других слов не должно следовать за этой фразой|не добавляйте ничего после этой фразы",
        "此短语后不得有其他文字|在此短语后不能有其他词语|不允许有其他文字出现在这个短语后面|在这个短语后不得有其他文字|这个短语之后不能有其他文字|不要在此短语之后添加任何内容|这句话之后不应有其他文字|此短语后不能有其他文字|此短语后不能有其他词语",
        "इस वाक्यांश के बाद कोई अन्य शब्द नहीं होना चाहिए|इस वाक्यांश के बाद कोई अन्य शब्द नहीं होने चाहिए|इस वाक्यांश के बाद कोई अन्य शब्द नहीं आने चाहिए|इस वाक्यांश के बाद कुछ भी न लिखें",
        "no other words should follow this phrase|no words should follow this phrase|no text should follow this phrase|do not add any text after this phrase|no other words may follow this phrase|nothing should follow this phrase"};
    const char*q=broad_take(s,tails[l],l);return q&&!*broad_space(q);
}
static bool broad_boundary(OutContract*c,const char*raw,const char*fold,const char*body,size_t l,bool owned,bool neg){
    if((!owned&&l!=7)||neg)return false;
    static const char*const start[]={"commencer par|débuter par","comenzar con|empezar con|iniciar con","iniziare con|cominciare con","começar com|iniciar com","начинаться|начаться","以|用","इस वाक्यांश से शुरू होना चाहिए|इस वाक्यांश के साथ शुरू होना चाहिए","start with|begin with"};
    static const char*const finish[]={"se terminer par|se terminer avec|finir par|conclure par","terminar con|finalizar con|acabar con|concluir con","terminare con|concludersi con|finire con","terminar com|finalizar com|concluir com","заканчиваться|завершаться|закончиться","以|用","इस वाक्यांश के साथ समाप्त होना चाहिए|इस वाक्यांश से समाप्त होना चाहिए","end with|finish with|conclude with"};
    static const char*const phrase[]={"la phrase exacte|la phrase suivante|cette phrase","la frase exacta|la siguiente frase|esta frase","la frase esatta|la seguente frase|questa frase","a frase exata|a seguinte frase|esta frase","точной фразой|следующей фразой|этой фразой","以下短语结尾|以下短语结束|以下短语|以下文字结尾","निम्नलिखित वाक्यांश|इस वाक्यांश","the exact phrase|this exact phrase|the following phrase|the phrase|the following words"};
    const char*p=body,*q=NULL;bool first=false;
    if(l==5){
        q=broad_take(p,"以以下短语结尾|以以下短语结束|以下短语结尾",l);
        if(q)p=q;else if((q=broad_take(p,"以以下短语开头|以下短语开头",l))){p=q;first=true;}
        else return false;
    }else if((q=broad_take(p,finish[l],l)))p=q;
    else if((q=broad_take(p,start[l],l))){p=q;first=true;}
    else return false;
    p=broad_space(p);if((q=broad_take(p,phrase[l],l)))p=broad_space(q);
    bool delimited=false;if((q=broad_colon(p))){p=q;delimited=true;}
    const char*a=locale_raw_cursor(raw,fold,p);if(!a)return false;
    char*value=NULL;const char*tail=NULL;
    if(!extract_literal(a,&value,&tail)){
        if(!delimited)return false;
        value=chat_trim(a);tail=a+strlen(a);
    }
    if(!value||!*value||strlen(value)>512){free(value);return false;}
    char*f=chat_uc_map(tail,strlen(tail),UC_TO_FOLD);if(!f){free(value);return false;}
    bool ok=first?!*broad_space(f):broad_tail_noextra(f,l);
    if(ok){char**slot=first?&c->prefix:&c->suffix;if(*slot)c->contradictory|=strcmp(*slot,value)!=0;else ok=chat_text(slot,value);if(ok)c->handled=true;}
    free(f);free(value);return ok;
}
static bool broad_title(OutContract*c,const char*body,size_t l,bool owned,bool neg){
    if(neg)return false;
    static const char*const noun[]={"un titre|titre","un título|título","un titolo|titolo","um título|título","заголовок","一个标题|标题","एक शीर्षक|शीर्षक","a title|the title|title"};
    static const char*const wrapper[]={"encadré par des doubles chevrons|encadré de doubles chevrons|entouré de doubles chevrons|entre doubles chevrons|encadré entre des doubles chevrons","envuelto en dobles corchetes angulares|entre dobles corchetes angulares|encerrado entre dobles corchetes angulares","racchiuso tra doppie parentesi angolari|tra doppie parentesi angolari","envolto em colchetes angulares duplos|envolvido em colchetes angulares duplos|entre colchetes angulares duplos","заключенный в двойные угловые скобки|заключённый в двойные угловые скобки|в двойных угловых скобках","并用双角括号|用双角括号|并用双尖括号|用双尖括号","होना चाहिए जो दोहरे कोणीय ब्रैकेट में लिपटा हो|दोहरे कोणीय ब्रैकेट में लिपटा हुआ|दोहरे कोणीय कोष्ठकों में","wrapped in double angular brackets|wrapped in double angle brackets|enclosed in double angular brackets|enclosed in double angle brackets|in double angle brackets|in double angular brackets"};
    static const char*const example[]={"c'est-à-dire|par exemple|comme","es decir|por ejemplo|como","cioè|ad esempio|per esempio","ou seja|por exemplo|como","например|то есть","例如|如","अर्थात्|उदाहरण के लिए","i.e.|for example|e.g.|such as"};
    const char*p=body,*q=broad_take(p,broad_lex[l].include,l);if(q){p=broad_space(q);owned=true;}
    if(!owned||!(q=broad_take(p,noun[l],l)))return false;
    p=broad_space(q);if((q=broad_comma(p)))p=q;
    if(!(q=broad_take(p,wrapper[l],l)))return false;
    p=broad_space(q);if((q=broad_comma(p)))p=q;
    if(!*p)return range_add(c,OUT_TITLES,1,SIZE_MAX);
    if(l==5&&(at(p,"（")||*p=='('))p+=*p=='('?1:3;
    q=broad_take(p,example[l],l);
    if(!q&&l==7){q=locale_take(p,"i.e. |e.g. ");}
    if(q)p=broad_space(q);else if(l!=5)return false;
    if((q=broad_colon(p)))p=q;
    if(!at(p,"<<"))return false;
    const char*z=find(p+2,">>");if(!z||z==p+2||z-p>256)return false;
    p=broad_space(z+2);
    if(l==5){if(at(p,"）"))p+=3;else if(*p==')')p++;if(at(p,"括起来"))p+=strlen("括起来");}
    return !*p&&range_add(c,OUT_TITLES,1,SIZE_MAX);
}
static const char *broad_sentence_end(const char*s){
    s=broad_space(s);if(*s=='.')return broad_space(s+1);if(at(s,"。")||at(s,"।")||at(s,"॥"))return broad_space(s+3);return NULL;
}
static bool broad_gaps(const char*s,size_t l,char marker[4]){
    static const char*const gap[]={"les paragraphes doivent être séparés par deux sauts de ligne|les paragraphes doivent être séparés par deux nouvelles lignes|les paragraphes doivent être séparés par deux lignes vides",
        "los párrafos deben estar separados por dos líneas nuevas|los párrafos deben separarse por dos líneas nuevas|los párrafos deben estar separados por dos saltos de línea",
        "i paragrafi dovrebbero essere separati da due righe vuote|i paragrafi dovrebbero essere separati da due nuove righe|i paragrafi devono essere separati da due righe vuote",
        "os parágrafos devem ser separados por duas novas linhas|os parágrafos devem ser separados por duas linhas novas|os parágrafos devem ser separados por duas linhas",
        "абзацы должны быть разделены двумя новыми строками|абзацы должны быть разделены двумя пустыми строками|параграфы должны быть разделены двумя пустыми строками|параграфы должны быть разделены двумя новыми строками",
        "段落之间应该用两个换行符分隔|段落之间应该用两个换行符隔开|段落之间应用两个换行符分隔",
        "पैराग्राफ के बीच में दो नई पंक्तियाँ होनी चाहिए|पैराग्राफों के बीच दो नई पंक्तियाँ होनी चाहिए|प्रत्येक अनुच्छेद के बीच में दो नई पंक्तियाँ होनी चाहिए",
        "the paragraphs should be separated by two new lines|the paragraphs must be separated by two new lines|paragraphs should be separated by two newlines|paragraphs must be separated by two newlines"};
    static const char*const divider[]={"les paragraphes doivent être séparés par le diviseur markdown|les paragraphes doivent être séparés par le séparateur markdown",
        "los párrafos deben estar separados por el divisor markdown|los párrafos deben separarse mediante el separador markdown",
        "i paragrafi dovrebbero essere separati dal divisore markdown|i paragrafi devono essere separati dal divisore markdown",
        "os parágrafos devem ser separados pelo divisor markdown|os parágrafos devem ser separados pelo separador markdown",
        "абзацы должны быть разделены разделителем маркдаун|параграфы должны быть разделены разделителем маркдаун",
        "段落之间用markdown分隔符|段落之间使用markdown分隔符","पैराग्राफों को मार्कडाउन विभाजक से अलग किया जाना चाहिए",
        "the paragraphs should be separated by the markdown divider|the paragraphs must be separated by the markdown divider|paragraphs should be separated by the markdown divider"};
    s=broad_space(s);const char*q=broad_take(s,gap[l],l);
    if(q&&!*broad_space(q)){marker[0]=0;return true;}
    q=broad_take(s,divider[l],l);if(!q)return false;s=broad_space(q);if((q=broad_colon(s)))s=q;
    if(!at(s,"***")&&!at(s,"---")&&!at(s,"___"))return false;
    memcpy(marker,s,3);marker[3]=0;s+=3;
    if(l==5&&(at(s,"隔开")||at(s,"分隔")))s+=strlen("隔开");
    return !*broad_space(s);
}
static bool broad_ordinal(const char**p,size_t l,size_t*index){
    static const char*const ord[][10]={
        {"premier|première","deuxième|second|seconde","troisième","quatrième","cinquième","sixième","septième","huitième","neuvième","dixième"},
        {"primer|primero|primera","segundo|segunda","tercer|tercero|tercera","cuarto|cuarta","quinto|quinta","sexto|sexta","séptimo|séptima","octavo|octava","noveno|novena","décimo|décima"},
        {"primo|prima","secondo|seconda","terzo|terza","quarto|quarta","quinto|quinta","sesto|sesta","settimo|settima","ottavo|ottava","nono|nona","decimo|decima"},
        {"primeiro|primeira","segundo|segunda","terceiro|terceira","quarto|quarta","quinto|quinta","sexto|sexta","sétimo|sétima","oitavo|oitava","nono|nona","décimo|décima"},
        {"первый|первом","второй|втором","третий|третьем","четвертый|четвёртый","пятый","шестой","седьмой","восьмой","девятый","десятый"},
        {"第一","第二","第三","第四","第五","第六","第七","第八","第九","第十"},
        {"पहला|पहले|पहली","दूसरा|दूसरे|दूसरी","तीसरा|तीसरे|तीसरी","चौथा|चौथे|चौथी","पाँचवाँ|पांचवां|पांचवाँ","छठा","सातवाँ|सातवां","आठवाँ","नौवाँ","दसवाँ"},
        {"first","second","third","fourth","fifth","sixth","seventh","eighth","ninth","tenth"}
    };
    const char*s=broad_space(*p),*q=NULL;
    for(size_t n=0;n<10;n++)if((q=broad_take(s,ord[l][n],l))){*index=n+1;*p=broad_space(q);return true;}
    if(l==5&&at(s,"第"))s+=strlen("第");
    size_t n=0;if(!quantity(&s,&n)||!n||n>64)return false;
    static const char*const suffix[]={"ème|er|e","º|ª|°","º|ª|°","º|ª|°","-й|-ый|-ой|-ий","个|個","वाँ|वां|वें","-th|-st|-nd|-rd|th|st|nd|rd"};
    q=locale_take(s,suffix[l]);if(!q&&l!=5)return false;if(q)s=q;
    *index=n;*p=broad_space(s);return true;
}
static bool broad_paragraphs(OutContract*c,const char*raw,const char*fold,const char*body,size_t l,bool owned,bool neg){
    if(!owned||neg)return false;
    static const char*const unit[]={"paragraphes|paragraphe","párrafos|párrafo","paragrafi|paragrafo","parágrafos|parágrafo","абзацев|абзаца|абзац|параграфов|параграфа|параграф","个段落|段落|段","पैराग्राफ|अनुच्छेद","paragraphs|paragraph"};
    static const char*const connectors[]={"et le|et la|et","y el|y la|y","e il|e la|e","e o|e a|e","и","并且|而且|且","और","and the|and"};
    static const char*const starters[]={"doit commencer par le mot|devrait commencer par le mot|doit commencer par","debe comenzar con la palabra|debería empezar con la palabra|debe empezar con la palabra",
        "dovrebbe iniziare con la parola|deve iniziare con la parola","deve começar com a palavra|deveria começar com a palavra",
        "должен начинаться со слова|должен начинаться с","的开头应该是|的开头必须是|应该以|应以|的首词应该是","", "should start with the word|must start with the word|should begin with the word|must begin with the word"};
    const char*p=body,*q=broad_take(p,broad_lex[l].include,l);if(q)p=broad_space(q);
    OutRange r={0};if(!broad_range(&p,l,&r)||!(q=broad_take(p,unit[l],l)))return false;
    p=broad_space(q);
    if(l==6&&(q=broad_take(p,"में होना चाहिए|होने चाहिए",l)))p=broad_space(q);
    char marker[4]={0};
    if((q=broad_sentence_end(p))){
        if(broad_gaps(q,l,marker)){
            bool ok=range_add(c,OUT_PARAGRAPHS,r.min,r.max);
            if(ok&&*marker){OutRule rr={OS_ALL,OM_PARA_DIVIDER,0,marker,{1,1,true}};ok=rule_insert(c,&rr,false);}
            return ok;
        }
    }
    const char*sentence=broad_sentence_end(p);
    if(sentence){
        p=sentence;
        static const char*const article[]={"le|la","el|la","il|la","o|a","","","","the"};
        if((q=broad_take(p,article[l],l)))p=broad_space(q);
    }else{
        if((q=broad_comma(p)))p=q;
        q=broad_take(p,connectors[l],l);if(!q)return false;p=broad_space(q);
    }
    size_t index=0;if(!broad_ordinal(&p,l,&index)||!(q=broad_take(p,unit[l],l)))return false;p=broad_space(q);
    if(l!=6){q=broad_take(p,starters[l],l);if(!q)return false;p=broad_space(q);}
    const char*a=locale_raw_cursor(raw,fold,p);if(!a)return false;
    char*value=NULL;const char*tail=NULL;if(!lexical_operand(a,true,&value,&tail))return false;
    char*f=chat_uc_map(tail,strlen(tail),UC_TO_FOLD);if(!f){free(value);return false;}p=broad_space(f);
    if(l==5&&(q=broad_take(p,"这个词|一词|开头",l)))p=broad_space(q);
    if(l==6&&(q=broad_take(p,"शब्द से शुरू होना चाहिए|शब्द से प्रारंभ होना चाहिए",l)))p=broad_space(q);
    bool ok=!*p;if(!ok&&(q=broad_sentence_end(p)))ok=broad_gaps(q,l,marker);
    if(ok&&r.max<index)r.min=index;
    if(ok){OutRule rr={OS_ALL,OM_PARA_START,(int)index,value,{1,1,true}};ok=rule_insert(c,&rr,false)&&range_add(c,OUT_PARAGRAPHS,r.min<index?index:r.min,r.max);}
    free(f);free(value);return ok;
}
static bool broad_postscript(OutContract*c,const char*raw,const char*fold,const char*body,size_t l,bool owned,bool neg){
    if(l!=7||!owned||neg)return false;
    const char*p=broad_take(body,"contain|include|have",l);if(!p)return false;
    const char*q=broad_take(p,"a postscript marker|a postscript",l);if(!q)return false;
    p=broad_space(q);if((q=broad_comma(p)))p=q;
    if((q=broad_take(p,"specifically the phrase|starting with|with the marker",l)))p=broad_space(q);else return false;
    const char*a=locale_raw_cursor(raw,fold,p);char*value=NULL;const char*tail=NULL;
    if(!a||!extract_literal(a,&value,&tail)||!value||!*value||strlen(value)>64){free(value);return false;}
    char*f=chat_uc_map(tail,strlen(tail),UC_TO_FOLD);if(!f){free(value);return false;}p=broad_space(f);
    if((q=broad_comma(p)))p=q;
    bool ok=!*p||chat_equal(p,"which indicates additional information or a final thought")||chat_equal(p,"which indicates additional information")||chat_equal(p,"which marks additional information");
    if(ok){OutRule rr={OS_ALL,OM_POSTSCRIPT,0,value,{1,1,true}};ok=rule_insert(c,&rr,false);}
    free(f);free(value);return ok;
}
static bool broad_capital_count(OutContract*c,const char*fold,size_t l){
    const char*s=fold,*q=NULL;
    if(l==7){
        q=broad_take(s,"in your response|in your answer",l);if(!q)return false;s=broad_space(q);
        if((q=broad_comma(s)))s=q;
        q=broad_take(s,"words in all capital letters should have|words in all capital letters should appear|words in uppercase should occur|uppercase words should appear|uppercase words should occur",l);
    }else if(l==4){
        q=broad_take(s,"в вашем ответе слова",l);if(!q)return false;s=broad_space(q);
        if((q=broad_comma(s)))s=q;
        q=broad_take(s,"написанные прописными буквами",l);if(!q)return false;s=broad_space(q);
        if((q=broad_comma(s)))s=q;
        q=broad_take(s,"должны встречаться",l);
    }
    if(!q)return false;
    s=broad_space(q);OutRange r={0};if(!broad_range(&s,l,&r))return false;
    q=broad_take(s,broad_lex[l].freq,l);return q&&!*broad_space(q)&&range_add(c,OUT_UPPER_WORDS,r.min,r.max);
}

static bool broad_output_control(OutContract*c,const char*raw){
    if(!raw||strlen(raw)>CHAT_QUERY_MAX||find(raw,"\r")||find(raw,"\n"))return false;
    char*fold=chat_uc_map(raw,strlen(raw),UC_TO_FOLD);if(!fold)return false;
    bool ok=false;
    for(size_t l=0;l<sizeof broad_lex/sizeof *broad_lex&&!ok;l++){
        bool owned=false,neg=false;const char*body=broad_body(fold,l,&owned,&neg);OutContract tmp={0};
        ok=broad_lexical(&tmp,raw,fold,body,l,owned,neg)||broad_sections(&tmp,raw,fold,body,l,owned,neg)||broad_layout(&tmp,body,l,owned,neg)||broad_case(&tmp,fold,body,l,owned,neg)||broad_boundary(&tmp,raw,fold,body,l,owned,neg)||broad_title(&tmp,body,l,owned,neg)||broad_paragraphs(&tmp,raw,fold,body,l,owned,neg)||broad_postscript(&tmp,raw,fold,body,l,owned,neg)||broad_capital_count(&tmp,fold,l);
        if(ok)ok=contract_merge(c,&tmp);
        contract_free(&tmp);
    }
    free(fold);return ok;
}

static bool localized_clause(OutContract *c,const char *raw){
    typedef struct {const char *lead,*exact,*min,*max,*less,*more;const char *unit[5];} LocaleCount;
    static const LocaleCount counts[]={
        {"votre réponse doit contenir ","exactement ","au moins ","au plus ","moins de ","plus de ",{"phrases","paragraphes","mots","caractères","puces"}},
        {"ta réponse doit contenir ","exactement ","au moins ","au plus ","moins de ","plus de ",{"phrases","paragraphes","mots","caractères","puces"}},
        {"tu respuesta debe contener ","exactamente ","al menos ","como máximo ","menos de ","más de ",{"oraciones","párrafos","palabras","caracteres","viñetas"}},
        {"la respuesta debe contener ","exactamente ","al menos ","como máximo ","menos de ","más de ",{"frases","párrafos","palabras","caracteres","viñetas"}},
        {"la tua risposta deve contenere ","esattamente ","almeno ","al massimo ","meno di ","più di ",{"frasi","paragrafi","parole","caratteri","punti elenco"}},
        {"sua resposta deve conter ","exatamente ","pelo menos ","no máximo ","menos de ","mais de ",{"frases","parágrafos","palavras","caracteres","tópicos"}},
        {"a resposta deve conter ","exatamente ","pelo menos ","no máximo ","menos de ","mais de ",{"frases","parágrafos","palavras","caracteres","marcadores"}},
        {"ваш ответ должен содержать ","ровно ","не менее ","не более ","меньше ","больше ",{"предложений","абзацев","слов","символов","пунктов"}},
        {"ответ должен содержать ","ровно ","не менее ","не более ","меньше ","больше ",{"предложения","абзаца","слова","символа","пункта"}},
        {"您的回答必须包含","恰好","至少","至多","少于","多于",{"个句子","个段落","个词","个字符","个项目符号"}},
        {"你的回答应包含","恰好","至少","至多","少于","多于",{"个句子","个段落","个词","个字符","个项目符号"}},
        {"आपके उत्तर में ","ठीक ","कम से कम ","अधिकतम ","से कम ","से अधिक ",{"वाक्य होने चाहिए","अनुच्छेद होने चाहिए","शब्द होने चाहिए","अक्षर होने चाहिए","बुलेट पॉइंट होने चाहिए"}}
    };
    static const int units[]={OUT_SENTENCES,OUT_PARAGRAPHS,OUT_WORDS,OUT_CHARACTERS,OUT_BULLETS};
    char *fold=chat_uc_map(raw,strlen(raw),UC_TO_FOLD);if(!fold)return false;
    clean(fold);size_t len=strlen(fold);
    if(len>=3&&!strcmp(fold+len-3,"।"))fold[len-3]=0;
    char *layout_raw=chat_trim(raw);if(!layout_raw){free(fold);return false;}clean(layout_raw);
    bool ok=broad_output_control(c,layout_raw)||title_wrapper_control(c,fold)||flex_title_control(c,fold)||count_illustration(c,fold)||locale_comma_control(c,fold)||numbered_section_control(c,layout_raw,fold)||locale_layout_control(c,layout_raw,fold)||localized_literal_placement(c,layout_raw,fold)||quotation_control_folded(c,fold)||multilingual_boundary(c,raw)||localized_cardinality(c,fold)||locale_output_count(c,fold)||flex_output_count(c,fold);
    free(layout_raw);
    for(size_t j=0;j<sizeof counts/sizeof *counts&&!ok;j++){
        const LocaleCount *l=&counts[j];if(!at(fold,l->lead))continue;
        const char *q=fold+strlen(l->lead),*const ops[]={l->exact,l->min,l->max,l->less,l->more};int mode=-1;
        for(int m=0;m<5;m++)if(at(q,ops[m])){q+=strlen(ops[m]);mode=m;break;}
        size_t n=0;if(mode<0||!quantity(&q,&n))continue;
        while(*q==' ')q++;
        for(size_t u=0;u<5;u++)if(chat_equal(q,l->unit[u])||(j==7&&chat_equal(q,counts[8].unit[u]))||(j==8&&chat_equal(q,counts[7].unit[u]))){
            size_t lo=n,hi=n;
            if(mode==1)hi=SIZE_MAX;else if(mode==2)lo=0;else if(mode==3){lo=n?0:1;hi=n?n-1:0;}else if(mode==4){lo=n+1;hi=SIZE_MAX;}
            ok=range_add(c,units[u],lo,hi);break;
        }
    }
    static const char *const json[]={"répondez au format json","répondez en json","responde en formato json","responde en json","rispondi in formato json","responda em formato json","ответьте в формате json","请以json格式回答","json प्रारूप में उत्तर दें"};
    static const char *const comma[]={"n'utilisez pas de virgules","ne mettez aucune virgule dans votre réponse","no uses comas","no utilices comas","non usare virgole","não use vírgulas","не используйте запятые","不要使用逗号","अल्पविराम का उपयोग न करें"};
    for(size_t j=0;j<sizeof json/sizeof *json&&!ok;j++)if(chat_equal(fold,json[j])){c->json=c->handled=ok=true;}
    for(size_t j=0;j<sizeof comma/sizeof *comma&&!ok;j++)if(chat_equal(fold,comma[j])){c->no_comma=c->handled=ok=true;}
    static const char *const quote[]={
        "entourez votre réponse de guillemets doubles","mettez toute votre réponse entre guillemets doubles","encierra toda tu respuesta entre comillas dobles","pon toda tu respuesta entre comillas dobles","racchiudi l'intera risposta tra virgolette doppie","racchiudi tutta la risposta tra virgolette doppie","coloque toda a sua resposta entre aspas duplas","coloque sua resposta inteira entre aspas duplas","заключите весь ответ в двойные кавычки","оберните весь ответ в двойные кавычки","поместите весь ответ в двойные кавычки","весь ответ должен быть заключен в двойные кавычки","将整个回答用双引号括起来","用双引号包裹整个回答","पूरे उत्तर को दोहरे उद्धरण चिह्नों में रखें"
    };
    for(size_t j=0;j<sizeof quote/sizeof *quote&&!ok;j++)if(chat_equal(fold,quote[j]))c->quoted=c->handled=ok=true;
    static const char *const upper[]={"écrivez entièrement en majuscules","écrivez votre réponse en majuscules","escribe toda tu respuesta en mayúsculas","scrivi tutta la risposta in maiuscolo","escreva toda a resposta em letras maiúsculas"};
    static const char *const lower[]={"écrivez entièrement en minuscules","écrivez votre réponse en minuscules","escribe toda tu respuesta en minúsculas","scrivi tutta la risposta in minuscolo","escreva toda a resposta em letras minúsculas"};
    for(size_t j=0;j<sizeof upper/sizeof *upper&&!ok;j++)if(chat_equal(fold,upper[j]))c->uppercase=c->handled=ok=true;
    for(size_t j=0;j<sizeof lower/sizeof *lower&&!ok;j++)if(chat_equal(fold,lower[j]))c->lowercase=c->handled=ok=true;
    free(fold);return ok;
}
/* Output representation is an independently scoped requirement.
 * Match requestative grammar, response ownership and serialization
 * together, not a bare occurrence of the file-format name. */
static bool json_control(OutContract*c,const char*raw){
    char *fold=chat_uc_map(raw,strlen(raw),UC_TO_FOLD);if(!fold)return false;
    clean(fold);const char *s=fold;
    if(at(s,"please "))s+=7;
    bool yes=false;
    static const struct{const char*intent,*owner,*format;} req[]={
        {"i want ","response","json"},{"i want ","output","json"},{"i want ","answer","json"},
        {"wrap ","response","json"},{"wrap ","answer","json"},{"return ","response","json"},
        {"je veux ","réponse","json"},{"je veux ","sortie","json"},{"veuillez ","réponse","json"},
        {"quiero ","respuesta","json"},{"quiero ","salida","json"},{"envuelve ","respuesta","json"},
        {"voglio ","risposta","json"},{"voglio ","output","json"},
        {"eu quero ","resposta","json"},{"eu quero ","saída","json"},{"quero ","resposta","json"},
        {"я хочу ","ответ","json"},{"я хочу ","вывод","json"},
        {"我希望","回答","json"},{"我希望","输出","json"},{"我想","回答","json"},{"请","回答","json"},
        {"मैं ","उत्तर","json"},{"मुझे ","उत्तर","json"},{"मैं ","आउटपुट","json"},
        {"回答","形式","json"},{"出力","形式","json"}
    };
    for(size_t j=0;j<sizeof req/sizeof *req&&!yes;j++){
        if(!at(s,req[j].intent)||!find(s,req[j].owner)||!find(s,req[j].format))continue;
        /* Format terminology or a serialization verb must accompany
           both intent and the owned output. Reject embedded questions,
           quoted material and explanatory clauses. */
        const char *const terms[]={"format","формат","formato","format","格式","形式","प्रारूप","wrapped","encapsul","envuel","racchius","envolv","обернут","заключен","包装","包裹","लपेट","लिपट"};
        for(size_t k=0;k<sizeof terms/sizeof *terms;k++)if(find(s,terms[k]))yes=true;
        if(strpbrk(s,"\"?:;.!\r\n")||find(s," if ")||find(s," because ")||find(s," why ")||find(s," example "))yes=false;
    }
    /* An explicit prohibition on text outside the serialized object
       is itself a complete envelope requirement. */
    static const struct{const char*neg,*outside;} noextra[]={
        {"do not add ","outside"},{"don't add ","outside"},{"no text ","outside"},
        {"ne ajoutez ","extérieur"},{"n'ajoutez ","extérieur"},{"ne mettez ","extérieur"},
        {"no añadas ","fuera"},{"no agregues ","fuera"},{"no añada ","fuera"},
        {"non aggiungere ","fuori"},{"não adicione ","fora"},{"не добавляйте ","вне"},
        {"不要","外"},{"json ","बाहर"}
    };
    for(size_t j=0;j<sizeof noextra/sizeof *noextra&&!yes;j++)if(at(s,noextra[j].neg)&&find(s,noextra[j].outside)&&find(s,"json")&&!strpbrk(s,"\"?:;.!\r\n"))yes=true;
    if(yes)c->json=c->handled=true;
    free(fold);return yes;
}
/* Imperative operators such as "make sure that" scope a following
 * output-owned proposition. Strip only a closed operator and an explicit
 * output owner; the operand must still pass the ordinary full grammar. */
static const char *assurance_body(const char*s){
    static const char*const operators[]={"make sure that ","make sure ","ensure that ","ensure ","please ensure that ","please make sure that ","see to it that "};
    static const char*const owners[]={"your response ","your answer ","the response ","the answer ","your output ","the output ","your entire response ","the entire response ","your entire answer ","the entire answer ","your text ","the text ","your result ","the result "};
    for(size_t i=0;i<sizeof operators/sizeof *operators;i++)if(at(s,operators[i])){
        const char*p=s+strlen(operators[i]);
        for(size_t j=0;j<sizeof owners/sizeof *owners;j++)if(at(p,owners[j]))return p;
    }
    return s;
}
#include "chat_output_grammar_private.h"
static bool parse_clause(OutContract *c,const char *raw){
    char *s=chat_trim(raw);if(!s)return false;
    size_t rawlen=strlen(s);
    if(rawlen>=2&&s[rawlen-1]=='.'&&(s[rawlen-2]=='!'||s[rawlen-2]=='?'||s[rawlen-2]=='.')){
        s[rawlen-1]=0;const char*a=s;if(at(a,"please "))a+=7;
        OutContract boundary={0};
        if(response_boundary(&boundary,a)&&boundary.suffix){
            bool ok=contract_merge(c,&boundary);contract_free(&boundary);free(s);return ok;
        }
        contract_free(&boundary);s[rawlen-1]='.';
    }
    clean(s);
    const char *a=s;if(at(a,"please "))a+=7;a=assurance_body(a);bool ok=true;
    if(at(a,"at the end of your response, please explicitly add a postscript starting with ")||at(a,"add a postscript starting with ")||at(a,"include a postscript starting with ")){
        char *original=chat_trim(raw);if(!original){free(s);return false;}
        const char *v=original;if(at(v,"please "))v+=7;
        bool parsed=rich_format(c,v);free(original);if(parsed){free(s);return true;}
    }
    const char *lex=a;const char *const subjects[]={"your entire response ","your entire answer ","the entire response ","the entire answer ","your response ","your answer ","the response ","the answer ","the text ","your result ","the result ","your output ","the output ","your text ","the entire output ","it "};
    for(size_t i=0;i<sizeof(subjects)/sizeof(*subjects);i++)if(at(lex,subjects[i])){lex+=strlen(subjects[i]);break;}
    const char *predicate=lex;
    if(at(predicate,"must ")&&!at(predicate,"must not "))predicate+=5;
    else if(at(predicate,"should ")&&!at(predicate,"should not "))predicate+=7;
    else if(at(predicate,"shall ")&&!at(predicate,"shall not "))predicate+=6;
    else if(at(predicate,"needs to "))predicate+=9;
    else if(at(predicate,"has to "))predicate+=7;
    else if(lex!=a&&at(predicate,"has "))predicate+=4;
    else if(lex!=a&&at(predicate,"contains "))predicate+=9;
    else if(lex!=a&&at(predicate,"includes "))predicate+=9;
    else if(lex!=a&&at(predicate,"consists of "))predicate+=12;
    if(json_control(c,a)||localized_clause(c,a)||rich_format(c,a)||parse_count(c,a)||(predicate!=a&&parse_count(c,predicate))||parse_case(c,a)||(predicate!=a&&parse_case(c,predicate))||parse_scoped(c,a)||parse_scope_tail(c,predicate)){}
    else if(chat_equal(a,"bullet points")||chat_equal(a,"use bullet points")||chat_equal(a,"answer in bullet points")||chat_equal(a,"respond in bullet points")||chat_equal(a,"in bullet points")||chat_equal(a,"箇条書きで答えて")||chat_equal(a,"箇条書きで")){c->bullets=true;c->handled=true;}
    else if(chat_equal(a,"numbered list")||chat_equal(a,"a numbered list")||chat_equal(a,"use a numbered list")||chat_equal(a,"use numbered list items")||chat_equal(a,"respond in a numbered list")||chat_equal(a,"in a numbered list")||chat_equal(a,"as a numbered list")||chat_equal(a,"番号付きリストで")){c->numbered=true;c->handled=true;}
    else if(chat_equal(predicate,"be in JSON format")||chat_equal(predicate,"be valid JSON")||chat_equal(predicate,"be formatted as JSON")||chat_equal(predicate,"be wrapped in JSON")||chat_equal(predicate,"be returned as JSON")||chat_equal(a,"return valid JSON")||chat_equal(a,"return the answer as JSON")||chat_equal(a,"json")||chat_equal(a,"in json")||chat_equal(a,"format your answer as json")||chat_equal(a,"respond in json")||chat_equal(a,"answer in json")||chat_equal(a,"as json")||chat_equal(a,"use json")||chat_equal(a,"JSON形式で答えて")||chat_equal(a,"JSON形式で")){c->json=true;c->handled=true;}
    else if(chat_equal(a,"do not use commas")||chat_equal(a,"do not use any commas")||chat_equal(a,"no commas")||chat_equal(a,"use no commas")||chat_equal(a,"without commas")||chat_equal(a,"avoid commas")||chat_equal(a,"you are not allowed to use any commas in your response")||chat_equal(a,"読点を使わないで")||chat_equal(a,"読点を使わずに")){c->no_comma=true;c->handled=true;}
    else if(chat_equal(a,"put your entire response in double quotes")||chat_equal(a,"put your answer in double quotes")||chat_equal(a,"enclose your entire response in double quotes")||chat_equal(a,"enclose your entire answer in double quotation marks")||chat_equal(a,"your entire response must be enclosed in double quotes")||chat_equal(a,"the entire answer should be enclosed in double quotation marks")||chat_equal(a,"wrap your response in double quotes")||chat_equal(a,"wrap your response in double quotation marks")||chat_equal(a,"wrap your entire response with double quotation marks")||chat_equal(a,"wrap your whole response with double quotation marks")||chat_equal(a,"enclose the answer in double quotation marks")){c->quoted=true;c->handled=true;}
    else if(at(a,"start with "))ok=literal(c,&c->prefix,a+11);
    else if(at(a,"end with "))ok=literal(c,&c->suffix,a+9);
    else if(parse_lexical(c,lex,OS_ALL)||(predicate!=lex&&parse_lexical(c,predicate,OS_ALL))){}
    else if(at(a,"冒頭を"))ok=literal(c,&c->prefix,a+strlen("冒頭を"))||ja_instruction_clause(a,c);
    else if(at(a,"末尾を"))ok=literal(c,&c->suffix,a+strlen("末尾を"))||ja_instruction_clause(a,c);
    else ok=ja_instruction_clause(a,c)||og_parse(c,a);
    free(s);return ok;
}
/* Merge only fully recognized constraint clauses. Quoted literals are
 * indivisible; a conjunction inside a numeric range is not a clause
 * separator. Failed speculative parses cannot mutate the adopted plan. */
static void merge_slot(OutContract *c,char **slot,char **from){
    if(!*from)return;
    if(*slot){
        size_t a=strlen(*slot),b=strlen(*from);const char *longer=a>=b?*slot:*from,*shorter=a>=b?*from:*slot;size_t n=a>=b?b:a;
        bool compatible=slot==&c->suffix?!strcmp(longer+strlen(longer)-n,shorter):!strncmp(longer,shorter,n);
        if(compatible&&b>a){free(*slot);*slot=*from;}
        else{c->contradictory|=!compatible;free(*from);}
    }else *slot=*from;
    *from=NULL;
}
static bool contract_merge(OutContract *c,OutContract *v){
    for(int i=0;i<OUT_UNITS;i++)if(v->range[i].active)range_add(c,i,v->range[i].min,v->range[i].max);
    c->handled|=v->handled;c->json|=v->json;c->quoted|=v->quoted;c->no_comma|=v->no_comma;c->bullets|=v->bullets;c->numbered|=v->numbered;
    c->uppercase|=v->uppercase;c->lowercase|=v->lowercase;c->contradictory|=v->contradictory||(c->uppercase&&c->lowercase);
    merge_slot(c,&c->prefix,&v->prefix);merge_slot(c,&c->suffix,&v->suffix);
    for(size_t i=0;i<v->rule_count;i++)if(!rule_insert(c,&v->rules[i],false))return false;
    c->contradictory|=c->bullets&&c->numbered;return true;
}
bool contract_intersect(OutContract *c,const OutContract *other){
    OutContract delta={0};if(!contract_clone(other,&delta))return false;
    bool ok=contract_merge(c,&delta);c->unparsed_constraint|=other->unparsed_constraint;
    contract_free(&delta);return ok;
}
/* Shared outer-scope scanner. A single quote inside a word is an
 * apostrophe, and a quoted literal owns its enclosed punctuation. */
static size_t control_quote(const char *base,const char *p,const char **close){
    if(*p=='"'){*close="\"";return 1;}
    if(at(p,"“")){*close="”";return 3;}
    if(at(p,"「")){*close="」";return 3;}
    if(at(p,"『")){*close="』";return 3;}
    if(at(p,"‘")){*close="’";return 3;}
    if(at(p,"«")){*close="»";return 2;}
    if(*p=='\''&&(p==base||!isalnum((unsigned char)p[-1]))&&strchr(p+1,'\'')){*close="'";return 1;}
    return 0;
}
static size_t control_separator(const char *p){
    if(at(p," and "))return 5;
    if(at(p,", and "))return 6;
    static const char *const joined[]={" et "," y "," e "," и "," und "," और ","，","、"};
    for(size_t i=0;i<sizeof joined/sizeof *joined;i++)if(at(p,joined[i]))return strlen(joined[i]);
    if(at(p,"; ")||at(p,", ")||at(p,". "))return 2;
    if(at(p,"、")||at(p,"；")||at(p,"。")||at(p,"।")||at(p,"॥")||at(p,"！"))return 3;
    if(*p=='\n'||*p==';')return 1;
    return 0;
}
static bool boundary_terminal_clause(const char*raw);
static bool clauses_impl(OutContract *c,const char *raw,unsigned depth,unsigned *budget){
    if(depth>12||!*budget||strlen(raw)>CHAT_TEXT_MAX)return false;
    --*budget;
    /* Prefer a fully parsed conjunction over a permissive single-clause
     * adapter, which may recognize a terminal boundary but not an earlier
     * independent count. Preserve a valid single parse when no complete
     * compound decomposition exists (e.g. literal lists or ranges). */
    OutContract single={0};bool lone=parse_clause(&single,raw);
    OutContract temp={0};
    const char *quote=NULL;
    for(const char *p=raw;*p&&*budget;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
        size_t w=control_quote(raw,p,&quote);if(w){p+=w;continue;}
        size_t n=control_separator(p);
        if(n&&p>raw&&p[n]){
            char *left=chat_slice(raw,(size_t)(p-raw));
            bool ok=left&&clauses_impl(&temp,left,depth+1,budget)&&((temp.suffix&&boundary_terminal_clause(p+n))||clauses_impl(&temp,p+n,depth+1,budget));free(left);
            if(ok){ok=contract_merge(c,&temp);contract_free(&temp);contract_free(&single);return ok;}
            contract_free(&temp);
        }
        p++;
    }
    bool ok=lone&&contract_merge(c,&single);contract_free(&single);return ok;
}
static bool clauses(OutContract *c,const char *raw,unsigned depth){
    unsigned budget=256;return clauses_impl(c,raw,depth,&budget);
}
bool contract_controls(const char *input,OutContract *c){
    *c=(OutContract){0};c->english=chat_is_english(input);
    if(!clauses(c,input,0)){contract_free(c);c->english=chat_is_english(input);c->handled=true;c->unparsed_constraint=true;}
    return true;
}
/* Pure format changes bind to a previous accepted output, not to the
 * input prompt or an arbitrary earlier topic. An additive operation
 * intersects requirements; a normal edit replaces the selected axis.
 * Explicit reset restores the adopted unformatted content. */
static bool reset_surface(const char *s){
    return chat_equal(s,"plain text")||chat_equal(s,"as plain text")||chat_equal(s,"in plain text")||chat_equal(s,"without formatting")||chat_equal(s,"書式なし")||chat_equal(s,"プレーンテキスト");
}
/* One outer quotation envelope is tolerated for actual response-control
 * speech, but an arbitrary quoted string is not an instruction. */
static bool previous_contract_impl(const char *input,OutContract *c,bool envelope);
static bool previous_contract(const char *input,OutContract *c){
    return previous_contract_impl(input,c,true);
}
static bool previous_contract_impl(const char *input,OutContract *c,bool envelope){
    if(envelope){
        char *trimmed=chat_trim(input);
        if(!trimmed)return false;
        size_t len=strlen(trimmed);
        const char*close=NULL;size_t width=control_quote(trimmed,trimmed,&close);
        if(width&&len>width+strlen(close)&&end(trimmed,close)){
            char*inner=chat_slice(trimmed+width,len-width-strlen(close));
            OutContract trial={0};trial.english=c->english;
            bool ok=inner&&previous_contract_impl(inner,&trial,false)&&trial.handled&&trial.owner==1&&contract_predicates(&trial);
            free(inner);free(trimmed);
            if(ok){*c=trial;return true;}
            contract_free(&trial);
        }else free(trimmed);
    }

    const char *a=input;if(at(a,"please "))a+=7;
    if(at(a,"now "))a+=4;
    bool additive=false;
    const char *const keep[]={"keep the previous requirements and add ","keep all previous conditions and add ","retain the previous constraints and add ","keep the rest unchanged and ","keep the other requirements and "};
    for(size_t j=0;j<sizeof keep/sizeof *keep;j++)if(at(a,keep[j])){a+=strlen(keep[j]);additive=true;break;}
    static const char *const additional[]={"also, ","also ","additionally, ","additionally ","in addition, ","furthermore, ","de plus, ","en outre, ","además, ","adicionalmente, ","inoltre, ","in aggiunta, ","além disso, ","adicionalmente, ","кроме того, ","также ","此外，","另外，","इसके अलावा, ","इसके अतिरिक्त, "};
    for(size_t j=0;j<sizeof additional/sizeof *additional;j++)if(at(a,additional[j])){a+=strlen(additional[j]);additive=true;break;}
    const struct {const char *head;unsigned owner;bool reset;} forms[]={
        {"format the previous answer ",1,false},{"format the previous response ",1,false},{"format your last answer ",1,false},
        {"make the previous answer ",1,false},{"make your last answer ",1,false},{"format the draft ",2,false},
        {"make the draft ",2,false},{"put the draft ",2,false},{"put the previous answer ",1,false},
        {"format it ",1,false},{"make it ",1,false},{"put it ",1,false},{"keep it to ",1,false},{"change it to ",1,false},{"change the previous answer to ",1,false},{"revise the previous answer to ",1,false},{"make the response ",1,false},
        {"rewrite it ",1,false},{"reformat it ",1,false},{"reformat the draft ",2,false},
        {"remove all formatting from the previous answer",1,true},{"remove all formatting from the draft",2,true},
        {"remove all formatting from it",1,true},{"前の回答を",1,false},{"直前の回答を",1,false},{"下書きを",2,false}
    };
    for(size_t i=0;i<sizeof(forms)/sizeof(*forms);i++)if(at(a,forms[i].head)){
        char *raw=chat_trim(a+strlen(forms[i].head));if(!raw)return false;clean(raw);
        const char *body=raw;
        bool pure_reset=forms[i].reset&&!*body;
        if(at(body,"in ")&&!at(body,"in exactly ")&&!at(body,"in at least ")&&!at(body,"in at most "))body+=3;
        bool reset=pure_reset||reset_surface(body);
        OutContract tmp={0};bool ok=reset||clauses(&tmp,body,0);
        free(raw);
        if(ok){tmp.english=c->english;tmp.handled=true;tmp.owner=forms[i].owner;tmp.additive=additive;tmp.reset=reset;tmp.deictic=tmp.owner==1&&(find(forms[i].head," it")||at(forms[i].head,"keep it"));*c=tmp;return true;}
        contract_free(&tmp);
    }
    /* An otherwise complete standalone response-control clause does not
       contain its own content request. Do not treat a new writing task
       or source payload as this operation. */
    const char *const standalone[]={ "the result must ","the result should ","your result must ","your result should ","the output must ","the output should ","your output must ","your output should ","your text must ","your text should ","the entire response ","your entire response ","the entire answer ","your entire answer ","the entire output ","entire output should be ","there should be ","paragraph ","the first paragraph ","the second paragraph ","the third paragraph ","the fourth paragraph ","the fifth paragraph ","add a postscript ","include a postscript ","at the end of your response, ","respond in ","answer in ","answer with ","finish your response ","finish your answer ","highlight at least ","include a title ","add a title ","include keywords ","do not include keywords ","in your response, ","in your answer, ","your answer must ","start with ","end with ","wrap your response ","wrap your entire response ","include the word ","include the phrase ","include the letter ","do not use ","avoid the word ","use exactly ","use at least ","use at most ","each ","every ","in each ","in every ","format your answer ","format your response ","your response must ","your response should ","the response must ","the answer must ","the text must ","it must ","it should ","include the words ","include the phrases ","avoid the words "};
    OutContract localized={0};
    /* A complete multi-clause standalone control may start with a
       localized explicit output owner. Only the full conjunction
       may become an edit; no content clause is silently dropped. */
    char*fold=chat_uc_map(a,strlen(a),UC_TO_FOLD);bool local_owner=false;
    if(fold){for(size_t i=0;i<sizeof locale_counts/sizeof *locale_counts&&!local_owner;i++){
        const char *p=fold,*q=locale_take(p,locale_counts[i].polite);if(q)p=locale_space(q);
        local_owner=locale_take(p,locale_counts[i].owner)||locale_take(p,locale_layouts[i].exist)||
            locale_take(p,locale_layouts[i].para)||locale_take(p,locale_layouts[i].highlight)||locale_take(p,locale_layouts[i].divider_subject);
    }free(fold);}
    if(!local_owner){char*f=chat_uc_map(a,strlen(a),UC_TO_FOLD);if(f){
        for(size_t l=0;l<sizeof broad_lex/sizeof *broad_lex&&!local_owner;l++){
            bool negative=false,owned=false;(void)broad_body(f,l,&owned,&negative);local_owner=owned;
        }
        free(f);
    }}
    if((local_owner&&clauses(&localized,a,0))||broad_output_control(&localized,a)||json_control(&localized,a)||localized_clause(&localized,a)||response_boundary(&localized,a)){
        localized.english=c->english;localized.owner=1;localized.deictic=true;localized.status_owner=true;localized.additive=additive;*c=localized;return true;
    }
    contract_free(&localized);
    bool eligible=additive||assurance_body(a)!=a;
    for(size_t i=0;i<sizeof(standalone)/sizeof(*standalone);i++)if(at(a,standalone[i]))eligible=true;
    if(!eligible){OutContract trial={0};char *raw=chat_trim(a);if(raw){clean(raw);eligible=og_parse(&trial,raw);free(raw);}contract_free(&trial);}
    if(eligible){
        OutContract tmp={0};if(clauses(&tmp,a,0)){tmp.english=c->english;tmp.owner=1;tmp.additive=additive;tmp.deictic=true;tmp.status_owner=!at(a,"it must ")&&!at(a,"it should ");*c=tmp;return true;}contract_free(&tmp);
    }
    return false;
}
static bool outer_colon(const char *s){
    const char *quote=NULL;
    for(const char *p=s;*p;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
        size_t w=control_quote(s,p,&quote);if(w){p+=w;continue;}
        if(*p==':'||at(p,"："))return true;
        p++;
    }return false;
}
static bool localized_request_head(const char *input){
    static const char *const heads[]={
        "écris ","écrivez ","rédige ","rédigez ","explique ","expliquez ","décris ","décrivez ","donne ","donnez ","présente ","résume ","quel ","quelle ","quels ","quelles ","que signifie ","qu'est-ce ",
        "escribe ","escriba ","redacta ","explica ","explique ","describe ","describa ","dame ","proporciona ","resume ","¿","qué ","cuál ","cuáles ","cómo ","por qué ",
        "scrivi ","scriva ","redigi ","spiega ","descrivi ","fornisci ","elenca ","riassumi ","che cosa ","cosa ","quale ","quali ","come ","perché ",
        "escreva ","escreve ","redija ","explique ","descreva ","forneça ","liste ","resuma ","o que ","qual ","quais ","como ","por que ",
        "напишите ","напиши ","объясните ","объясни ","опишите ","опиши ","расскажите ","расскажи ","перечислите ","составьте ","предоставьте ","что ","как ","почему ","какие ","какой ","какая ","пожалуйста ",
        "请","写","解释","描述","列出","总结","什么","如何","为什么","怎样","给出","介绍",
        "कृपया ","लिखिए ","बताइए ","समझाइए ","वर्णन ","क्या ","कैसे ","क्यों "
    };
    char *s=chat_uc_map(input,strlen(input),UC_TO_FOLD);if(!s)return false;bool yes=false;
    for(size_t j=0;j<sizeof heads/sizeof *heads&&!yes;j++)yes=at(s,heads[j]);
    if(!yes&&strlen(s)>3){
        static const char *const hindi[]={" लिखें"," बताएं"," बताइए"," समझाएं"," क्या है"," वर्णन करें"," सूची बनाएं"};
        for(size_t j=0;j<sizeof hindi/sizeof *hindi&&!yes;j++)yes=find(s,hindi[j])!=NULL;
    }
    free(s);return yes;
}
static bool request_head(const char *input){
    /* Never reinterpret instructions in a premise, source payload, or
       external-effect command. The content parser retains those scopes. */
    if(at(input,"覚えて")||at(input,"忘れて")||at(input,"記憶")||at(input,"remember ")||at(input,"forget ")||at(input,"if ")||at(input,"もし")||at(input,"send ")||at(input,"delete "))return false;
    const char *const head[]={ "given ", "based on ", "using ", "imagine ", "suppose ", "answer ", "provide ", "identify ", "find ", "name ", "recommend ", "suggest ", "translate ", "compare ", "also cover ","also discuss ","also explain ","add coverage of ","include a section on ","add a section about ","remove the section about ","add a section on ","add sections on ","remove the section on ","drop the section on ","replace the section on ","change the audience to ","do the same for ","same for ","now do the same for ","write ","draft ","create ","generate ","compose ","produce ","prepare ","paraphrase ","rephrase ","rewrite ","turn ","format ","tell me ","tell ","give me ","please ","could you ","can you ","calculate ","compute ","convert ","what ","which ","who ","why ","how ","where ","when ","is ","are ","was ","were ","did ","does ","do ", "explain ","describe ","define ","summarize ","make the draft ","make the message ","revise the draft ","address the draft ","change the draft recipient ","show ","list "};
    for(size_t i=0;i<sizeof(head)/sizeof(*head);i++)if(at(input,head[i]))return true;
    const char *const ja[]={"書いて","作って","生成して","説明して","教えて","計算して","換算して","答えて","比較して","観点に追加して","節を追加して","節を削除して","同じ形式で","同じように","とは","何ですか","？"};
    for(size_t i=0;i<sizeof(ja)/sizeof(*ja);i++)if(chat_contains(input,ja[i]))return true;
    return localized_request_head(input);
}
const char *contract_continuation_body(const char *input){
    /* 前の条件を再利用する明示的な接続句を共通の継承操作へ写像する。
       接続句以降が実際の要求でなければ、引用や説明を操作にしない。 */
    static const char *const wrappers[]={
        "Same format:","Use the same format:","Keep the same format:","In the same format,","Using the same format,",
        "With the same format,","With the same requirements,","With the previous requirements,",
        "Keeping the previous requirements,","Keeping all previous constraints,","Under the same constraints,",
        "Keep the previous requirements:","Keep the previous constraints:","Use the previous format:",
        "同じ形式で：","同じ形式で、","同じ書式で：","同じ書式で、","前の条件を維持して、","同じ条件で、",
        "Dans le même format,","Avec le même format,","Avec les mêmes contraintes,","En gardant les mêmes exigences,","Même format :","Même format:",
        "En el mismo formato,","Con el mismo formato,","Con las mismas restricciones,","Manteniendo los mismos requisitos,","Mismo formato:",
        "Nello stesso formato,","Con lo stesso formato,","Con gli stessi vincoli,","Mantenendo gli stessi requisiti,","Stesso formato:",
        "No mesmo formato,","Com o mesmo formato,","Com as mesmas restrições,","Mantendo os mesmos requisitos,","Mesmo formato:",
        "В том же формате,","С теми же ограничениями,","Сохраняя предыдущие требования,","Тот же формат:",
        "使用相同的格式，","用相同的格式，","保持相同的格式：","保持之前的要求，","在相同的限制下，",
        "उसी प्रारूप में,","उसी प्रारूप में:","समान प्रारूप में,","पिछली शर्तों को बनाए रखते हुए,"
    };
    const char *a=input;if(at(a,"please "))a+=7;
    for(size_t i=0;i<sizeof wrappers/sizeof *wrappers;i++)if(at(a,wrappers[i])){
        const char *body=a+strlen(wrappers[i]);while(isspace((unsigned char)*body))body++;
        if(*body&&(request_head(body)||passage_question_payload(body)||content_question_mode(body,NULL,NULL,NULL)!=CONTENT_NONE))return body;
    }
    return NULL;
}
/* Devanagari sentence marks are needed in a multilingual format
 * request, but are kept local to that ownership parser rather than
 * silently changing all document and writing segmentation. */
static size_t contract_sentences(const char*input,char**parts,size_t cap){
    if(!find(input,"।")&&!find(input,"॥"))return lang_sentences(input,parts,cap);
    const char *begin=input,*p=input,*quote=NULL;size_t n=0;
    for(;*p;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
        size_t w=control_quote(input,p,&quote);if(w){p+=w;continue;}
        if(at(p,"।")||at(p,"॥")){
            p+=3;char *segment=chat_slice(begin,(size_t)(p-begin));
            if(!segment||n==cap){free(segment);goto fail;}
            size_t count=lang_sentences(segment,parts+n,cap-n);free(segment);
            if(!count)goto fail;
            n+=count;begin=p;continue;
        }
        p++;
    }
    if(quote)goto fail;
    if(*begin){if(n==cap)goto fail;size_t count=lang_sentences(begin,parts+n,cap-n);if(!count){char *t=chat_trim(begin);bool empty=t&&!*t;free(t);if(!empty)goto fail;}n+=count;}
    return n;
fail:
    for(size_t i=0;i<n;i++){free(parts[i]);parts[i]=NULL;}
    return 0;
}
static bool eligible(const char *input){
    if(!request_head(input)){
        /* An independently stated, response-owned serialization
           directive can accompany an otherwise unknown content request.
           No such inference is made across explicit source ownership. */
        if(outer_colon(input)||at(input,"remember ")||at(input,"forget ")||at(input,"send ")||at(input,"delete ")||at(input,"if ")||at(input,"覚えて")||at(input,"忘れて")||at(input,"もし"))return false;
        char *parts[64]={0};size_t n=contract_sentences(input,parts,64);bool found=false;
        for(size_t j=0;j<n;j++){
            OutContract f={0};
            if(j){
                /* An explicit response-owned clause remains a control
                   even when the content request uses an unfamiliar
                   verb or subject. The complete control grammar still
                   has to accept it; never scan colon-owned payload. */
                const char*const owners[]={"your response ","the response ","your answer ","the answer ","respond ","answer in ","format your ","wrap your ","finish your ","end your ","start your ","回答は","回答を","返答は","返答を","回答全体","出力全体","応答全体","回答には","各段落","各文","各行","各項目","段落ごとに","文ごとに","行ごとに","項目ごとに"};
                bool owned=assurance_body(parts[j])!=parts[j];
                for(size_t k=0;k<sizeof owners/sizeof *owners;k++)if(at(parts[j],owners[k]))owned=true;
                if(json_control(&f,parts[j])||localized_clause(&f,parts[j])||(owned&&clauses(&f,parts[j],0)))found=true;
            }
            contract_free(&f);free(parts[j]);
        }
        return found;
    }
    if(!outer_colon(input))return true;
    const char *quote=NULL,*segment=input;
    for(const char*p=input;*p;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
        size_t w=control_quote(input,p,&quote);if(w){p+=w;continue;}
        if(*p==':'||at(p,"：")){
            if(segment==input)return false; /* ordinary source payload */
            OutContract c={0};bool ok=response_boundary(&c,segment)||rich_format(&c,segment)||localized_clause(&c,segment);
            contract_free(&c);return ok;
        }
        if((*p=='.'||*p=='?'||*p=='!'||*p=='\n')&&isspace((unsigned char)p[1])){
            segment=p+1;while(isspace((unsigned char)*segment))segment++;
        }
        p++;
    }
    return false;
}
/* Peel complete, independently meaningful prefix controls. Nothing
 * downstream is scanned until the prefix is recognized. A prefix
 * before a source-bearing command cannot turn payload text into a
 * directive: the remaining request is passed to the ownership parser. */
static size_t prefix_separator(const char *p){
    if(*p==','||*p==';'||*p==':'||*p=='\n')return 1;
    if((*p=='.'||*p=='!'||*p=='?')&&isspace((unsigned char)p[1]))return 1;
    if(at(p,"、")||at(p,"。")||at(p,"；")||at(p,"："))return 3;
    if(at(p," and "))return 5;
    return 0;
}
static bool prefix_controls(const char *input,OutContract *c,const char **body){
    *body=input;const char *a=input;
    for(unsigned pass=0;pass<16;pass++){
        const char *quote=NULL;bool found=false;
        for(const char *p=a;*p&&(size_t)(p-a)<=CHAT_QUERY_MAX;){
            if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
            size_t w=control_quote(a,p,&quote);if(w){p+=w;continue;}
            size_t n=prefix_separator(p);
            if(n&&p>a){
                const char *z=p+n;while(isspace((unsigned char)*z))z++;
                if(*z){
                    char *left=chat_slice(a,(size_t)(p-a));if(!left)return false;
                    OutContract tmp={0};bool parsed=clauses(&tmp,left,0);free(left);
                    if(parsed){bool ok=contract_merge(c,&tmp);contract_free(&tmp);if(!ok)return false;a=z;found=true;break;}
                    contract_free(&tmp);
                }
                /* Do not cross a source separator when the preceding
                   phrase is not a complete control. */
                if(*p==':'||at(p,"："))break;
            }
            p++;
        }
        if(!found)break;
    }
    if(c->handled&&request_head(a))*body=a;
    else contract_free(c);
    return true;
}
/* Detach an entirely parsed suffix, not just the earliest keyword.
 * Suffix candidates are quoted-span safe and require a complete
 * predicate conjunction. Embedded subject/genre modifiers are handled
 * separately rather than changing the meaning of the payload. */
/* A relative clause on a domain object is not a formatting request.
   Lexical-output modifiers can bind to a requested artifact, or to an
   explicit response action, never by mere occurrence of a word marker.
   The topic boundary matters for relative clauses ("a report about X
   that contains ..."). */
static bool artifact_head(const char *s){
    if(at(s,"please "))s+=7;
    const char *const heads[]={"write ","draft ","compose ","prepare ","create ","generate ","produce ","give me ","rewrite ","paraphrase ","rephrase "};
    for(size_t j=0;j<sizeof heads/sizeof *heads;j++)if(at(s,heads[j]))return true;
    return false;
}
static bool lexical_output_owner(const char *s,const char *p,bool relative){
    if(!artifact_head(s))return !relative&&(at(s,"answer ")||at(s,"respond ")||at(s,"explain ")||at(s,"describe "));
    if(!relative)return true;
    const char *const topic[]={" about "," on "," regarding "," of "," for "," from "," based on "," to "};
    for(const char *a=s;a<p;a++)for(size_t j=0;j<sizeof topic/sizeof *topic;j++)
        if(at(a,topic[j]))return false;
    return true;
}
static bool suffix_control_impl(OutContract *c,char *s,unsigned depth){
    if(depth>=OUT_RULE_MAX){c->unparsed_constraint=true;c->handled=true;return true;}
    const char *quote=NULL;
    for(char *p=s;*p;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
        size_t w=control_quote(s,p,&quote);if(w){p+=w;continue;}
        /* Elliptical quantifier: "N sentences, each with ...". The
           immediate plural unit supplies the owned scope, not the whole
           response. Preserve both the preceding cardinality and the
           explicitly quantified nested condition. */
        if(at(p,", each with ")||at(p,", each having ")){
            const char *a=p;while(a>s&&isalpha((unsigned char)a[-1]))a--;
            const char *unit=NULL;size_t z=(size_t)(p-a);
            if(z==9&&at(a,"sentences"))unit="sentence";
            else if(z==10&&at(a,"paragraphs"))unit="paragraph";
            else if(z==5&&at(a,"lines"))unit="line";
            else if(z==5&&at(a,"items"))unit="item";
            if(unit){
                const char *rest=p+(at(p,", each with ")?12:14);
                ChatBuf scoped={0};OutContract tmp={0};
                bool built=cb_fmt(&scoped,"each %s has %s",unit,rest);
                bool parsed=built&&clauses(&tmp,scoped.s,0);
                free(scoped.s);
                if(parsed){
                    bool ok=contract_merge(c,&tmp);contract_free(&tmp);
                    if(!ok)return false;
                    *p=0;clean(s);
                    return suffix_control_impl(c,s,depth+1);
                }
                contract_free(&tmp);
            }
        }
        const char *tail=NULL;
        if(at(p," in ")||at(p," as "))tail=p+1;
        else if(at(p," with ")||at(p," using ")||at(p," containing ")||at(p," including "))tail=p+1;
        else if(at(p," that contains ")||at(p," which contains "))tail=p+6;
        else if(at(p," that includes "))tail=p+6;
        else if(at(p," and "))tail=p+5;
        else if(at(p,", ")||at(p,"; "))tail=p+2;
        else if(at(p,"、"))tail=p+3;
        /* A localized coordination marker may join two different
           operations: requesting content and independently constraining
           the response. Detach only a completely parsed output clause,
           never a generic noun or proposition joined by a conjunction. */
        bool locale_join=false;
        if(!tail&&p>s){
            static const char*const joins[]={" et "," y "," e "," и "," और ","，","、","；","并且","並且","而且"};
            for(size_t j=0;j<sizeof joins/sizeof *joins;j++)if(at(p,joins[j])){
                const char*q=p+strlen(joins[j]);
                if(*q){tail=q;locale_join=true;}break;
            }
        }
        if(tail&&p>s&&*tail&&strlen(tail)<=CHAT_QUERY_MAX){
            OutContract tmp={0};bool parsed=clauses(&tmp,tail,0);
            if(!parsed&&at(p," with ")){contract_free(&tmp);parsed=clauses(&tmp,p+6,0);}
            if(parsed){
                if(locale_join){
                    /* A localized parser must positively identify the
                       response-control grammar at the right edge. */
                    OutContract exact={0};bool owned=localized_clause(&exact,tail)||json_control(&exact,tail);
                    contract_free(&exact);
                    if(!owned){contract_free(&tmp);p++;continue;}
                }
                bool relative=at(p," that contains ")||at(p," which contains ")||at(p," that includes ");
                bool lexical_adjunct=relative||at(p," with ")||at(p," using ")||at(p," containing ")||at(p," including ");
                /* Numeric/layout "with" remains universal. Only lexical
                   requirements introduced by ambiguous adjuncts require a
                   demonstrably textual output owner. */
                if(lexical_adjunct&&tmp.rule_count&&!lexical_output_owner(s,p,relative)){contract_free(&tmp);p++;continue;}
                bool ok=contract_merge(c,&tmp);contract_free(&tmp);if(!ok)return false;
                *p=0;clean(s);return suffix_control_impl(c,s,depth+1);
            }
            contract_free(&tmp);
        }
        p++;
    }
    return true;
}
static bool suffix_control(OutContract *c,char *s){return suffix_control_impl(c,s,0);}
/* A count adjective belongs to the document form, not the theme. The
 * recognized unit must be followed by a supported artifact noun. */
/* Localized writing tasks may bind their cardinality directly to
 * the generated document. A final "de N mots" operand is a document
 * measure only if the head is a writing operation and the preceding
 * noun carries the requested artifact type. */
static bool localized_artifact_measure(OutContract*c,char*s){
    typedef struct{const char*head,*article,*artifact,*link,*units[4];} G;
    static const G g[]={
        {"écris |écrivez |rédige |rédigez |composez ","un |une |le |la ","texte|article|rapport|histoire|essai|résumé|poème|lettre"," de ",{"mots","phrases","paragraphes","caractères"}},
        {"escribe |escriba |redacta |redacte |compón ","un |una |el |la ","texto|artículo|informe|historia|ensayo|resumen|poema|carta"," de ",{"palabras","oraciones|frases","párrafos","caracteres"}},
        {"scrivi |scriva |redigi |rediga |componi ","un |una |il |la ","testo|articolo|rapporto|storia|saggio|riassunto|poesia|lettera"," di ",{"parole","frasi","paragrafi","caratteri"}},
        {"escreva |escreve |redija |componha ","um |uma |o |a ","texto|artigo|relatório|história|ensaio|resumo|poema|carta"," de ",{"palavras","frases","parágrafos","caracteres"}}
    };
    const int units[]={OUT_WORDS,OUT_SENTENCES,OUT_PARAGRAPHS,OUT_CHARACTERS};
    char*f=chat_uc_map(s,strlen(s),UC_TO_FOLD);if(!f)return false;
    bool ok=true;
    for(size_t i=0;i<sizeof g/sizeof *g;i++){
        const char*p=locale_take(f,g[i].head);if(!p)continue;
        p=locale_space(p);const char*a=locale_take(p,g[i].article);if(a)p=locale_space(a);
        const char*z=locale_take(p,g[i].artifact);if(!z||!at(z,g[i].link))continue;
        const char*v=z+strlen(g[i].link);size_t n=0;
        if(!quantity(&v,&n)||!n)continue;
        v=locale_space(v);
        for(size_t j=0;j<4;j++){
            const char*b=locale_take(v,g[i].units[j]);if(!b||(*b&&!isspace((unsigned char)*b)))continue;
            /* Preserve any following topic qualifier. The measure may
               be the entire tail or precede an explicit topic link. */
            const char*t=locale_space(b);
            if(*t&&!at(t,"sur ")&&!at(t,"sobre ")&&!at(t,"su ")&&!at(t,"a proposito ")&&!at(t,"à propos "))continue;
            size_t start=(size_t)(z-f),end=(size_t)(b-f);
            if(end>strlen(s))continue;
            char*prefix=chat_uc_map(s,end,UC_TO_FOLD);
            bool same=prefix&&strlen(prefix)==end&&!memcmp(prefix,f,end);free(prefix);
            if(!same)continue;
            ok=range_add(c,units[j],n,n);
            if(ok)memmove(s+start,s+end,strlen(s+end)+1);
            free(f);return ok;
        }
    }
    free(f);return ok;
}
static bool artifact_modifier(OutContract *c,char *s){
    const char *a=s;const char *const heads[]={"write ","draft ","compose ","prepare ","create ","generate ","produce "};
    bool head=false;
    if(at(a,"please "))a+=7;
    for(size_t i=0;i<sizeof heads/sizeof *heads;i++)if(at(a,heads[i])){a+=strlen(heads[i]);head=true;break;}
    if(!head)return localized_artifact_measure(c,s);
    if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;
    const char *b=a;size_t n=0;if(!quantity(&b,&n)||*b!='-')return true;b++;
    static const struct{const char *name;int unit;} units[]={{"line ",OUT_LINES},{"sentence ",OUT_SENTENCES},{"paragraph ",OUT_PARAGRAPHS},{"word ",OUT_WORDS},{"character ",OUT_CHARACTERS}};
    for(size_t i=0;i<sizeof units/sizeof *units;i++)if(at(b,units[i].name)){
        const char *genre=b+strlen(units[i].name);const char *const genres[]={"poem ","dialogue ","conversation ","story ","article ","report ","overview ","explanation ","guide ","essay ","message ","email ","plan ","proposal "};
        bool licensed=false;for(size_t j=0;j<sizeof genres/sizeof *genres;j++)if(at(genre,genres[j]))licensed=true;
        if(licensed){range_add(c,units[i].unit,n,n);memmove((char*)a,genre,strlen(genre)+1);}break;
    }
    return true;
}
/* A compound layout directive includes a numbered illustration. Match
 * the complete grammar and its two consistent marker examples before
 * removing it from the semantic request. Never scan through a source
 * delimiter or a quoted span. */
/* A repeat-then-answer request copies the exact source request, not a
 * synthesized summary. The repeat directive itself is not the operand.
 * Localized lexical operators share the existing prefix contract. */
static const char* repeat_request_span(const char*raw){
    typedef struct{const char*start,*request,*exact,*answer,*exclude;} RepeatGrammar;
    static const RepeatGrammar g[]={
        {"first repeat |repeat |restate ","the request|my request|the question|my question|the prompt","word for word|verbatim|without change|exactly","then answer|then give your answer|before answering|then respond|then provide your answer","does not include this sentence|exclude this instruction|do not include this instruction"},
        {"répétez d'abord |d'abord, répétez |répète d'abord |répétez |répète ","la demande|ma demande|la requête|la question|mon message","mot pour mot|sans modification|à l'identique|sans changement|textuellement","puis répondez|puis réponds|puis donnez votre réponse|avant de répondre|ensuite répondez","n'inclut pas cette phrase|ne comprend pas cette phrase|sans inclure cette instruction|n’inclut pas cette phrase"},
        {"primero repite |primero, repite |primero repita |repite |repita ","la solicitud|mi solicitud|la petición|la pregunta|mi petición","palabra por palabra|sin cambios|literalmente|sin modificar","luego responde|luego responda|luego da tu respuesta|después responde|antes de responder|luego proporciona tu respuesta","no incluye esta frase|no incluye esta oración|excluye esta instrucción|no incluya esta instrucción"},
        {"prima ripeti |per prima cosa ripeti |ripeti |ripeta ","la richiesta|la mia richiesta|la domanda|il prompt","parola per parola|senza modifiche|senza cambiamenti|letteralmente","poi rispondi|poi dai la tua risposta|quindi rispondi|prima di rispondere|poi fornisci la tua risposta","non include questa frase|non comprende questa frase|escludi questa istruzione"},
        {"primeiro repita |primeiro, repita |repita ","a solicitação|o pedido|meu pedido|a pergunta|a minha solicitação","palavra por palavra|sem alterações|sem mudanças|literalmente","depois responda|em seguida responda|depois dê sua resposta|antes de responder|em seguida dê sua resposta","não inclui esta frase|não inclua esta instrução|não inclui esta instrução"},
        {"сначала повторите |сначала повтори |повторите |повтори ","запрос|мой запрос|задание|вопрос|мою просьбу","слово в слово|дословно|без изменений","затем ответьте|затем дайте ответ|потом ответьте|перед ответом|а затем ответьте","не включает это предложение|не включает данное предложение|не включайте эту инструкцию"},
        {"首先逐字重复|首先重复|先逐字重复|先重复|请先重复|請先重複","请求|我的请求|問題|问题|要求|提示","逐字|原文|不作任何更改|不做任何修改|一字不差|原封不动","然后回答|然后给出你的回答|然后给出答案|再回答|然後回答","不包括这句话|不包含这句话|不包括此句|不包含此句|不包括这条指令"},
        {"पहले |सबसे पहले ","अनुरोध|मेरे अनुरोध|प्रश्न|मेरे प्रश्न","शब्दशः|शब्द दर शब्द|बिना बदलाव|बिना परिवर्तन|ज्यों का त्यों","फिर उत्तर दें|फिर अपना उत्तर दें|उसके बाद उत्तर दें|फिर जवाब दें","इस वाक्य को शामिल नहीं|इस वाक्य में शामिल नहीं|यह वाक्य शामिल नहीं"}
    };
    /* Scan only to the first sentence terminal outside a parenthesis.
       A following task is never swallowed by the serialization directive. */
    const char*p=raw;unsigned depth=0;
    for(;*p&&p-raw<1200;p++){
        if(*p=='(')depth++;else if(*p==')'&&depth)depth--;
        if(!depth&&(*p=='.'||*p=='!'||*p=='?'||*p=='\n'||at(p,"。")||at(p,"।")))break;
    }
    if(depth||p==raw||p-raw>=1200)return NULL;
    const char*z=p;if(*z=='.'||*z=='!')z++;else if(at(z,"。")||at(z,"।"))z+=3;
    char*fold=chat_uc_map(raw,(size_t)(p-raw),UC_TO_FOLD);if(!fold)return NULL;
    bool found=false;
    for(size_t j=0;j<sizeof g/sizeof *g&&!found;j++){
        const RepeatGrammar*x=g+j;
        if(!control_lexeme(fold,x->start,true)||!control_lexeme(fold,x->request,false)||
           !control_lexeme(fold,x->exact,false)||!control_lexeme(fold,x->answer,false))continue;
        const char *paren=strchr(fold,'(');
        if(paren&&(!control_lexeme(paren,x->exclude,false)||!end(fold,")")))continue;
        if(j==7&&!control_lexeme(fold,"दोहराएं|दोहराएँ|दोहराइए|दोहराना",false))continue;
        char*main=paren?chat_slice(fold,(size_t)(paren-fold)):chat_dup(fold);
        if(!main)break;
        clean(main);
        size_t n=strlen(main);if(n&&main[n-1]==',')main[n-1]=0;
        bool terminal=false;
        for(const char*op=x->answer;*op;){
            const char*sep=strchr(op,'|');size_t len=sep?(size_t)(sep-op):strlen(op);
            size_t m=strlen(main);if(m>=len&&!strncmp(main+m-len,op,len))terminal=true;
            if(!sep)break;
            op=sep+1;
        }
        free(main);if(!terminal)continue;
        found=true;
    }
    free(fold);return found?z:NULL;
}
/* An explicitly introduced Markdown list illustration specifies its
 * serialization, not its sample content. Parse the language's directive,
 * layout noun, format and example operator separately; require actual
 * item lines. Do not bind random quoted or colon-owned source material. */
static const char* bullet_illustration_span(const char*raw){
    typedef struct{const char*verb,*noun,*format,*example,*glue;bool joined;} G;
    static const G g[]={
        {"use|format|write|present","bullet points|bullet list|bulleted list|bullets|list items","markdown","such as|for example|e.g.|like this|as follows","the|a|in|with|using|format|please|your response|your answer|the response|the answer",false},
        {"utilisez|utilise|présentez|formatez","points de liste à puces|liste à puces|points à puces|puces","markdown","comme suit|par exemple|comme|tel que|tels que","les|des|une|en|au|format|avec|veuillez|votre réponse|la réponse",false},
        {"usa|use|utiliza|utilice|presenta|formatea","lista con viñetas|puntos con viñetas|puntos de viñeta|viñetas","markdown","por ejemplo|como sigue|como los siguientes|como este|como","los|las|una|en|con|formato|por favor|tu respuesta|su respuesta",false},
        {"usa|utilizza|presenta|formatta","elenco puntato|punti di elenco|punti elenco|punti elenco puntati","markdown","ad esempio|per esempio|come segue|come","i|un|in|con|formato|per favore|la tua risposta",false},
        {"use|utilize|apresente|formate","lista com marcadores|pontos com marcadores|itens de lista|marcadores|tópicos","markdown","por exemplo|como segue|como a seguir|como","os|uma|em|com|formato|por favor|sua resposta",false},
        {"используйте|используй|оформите|представьте","маркированный список|маркированные списки|маркированные пункты|пункты списка","markdown","например|следующим образом|такие как|как","в|формате|с|помощью|пожалуйста|ответ|ваш ответ",false},
        {"请使用|請使用|请用|請用|使用|用","项目符号列表|項目符號列表|项目符号|項目符號|无序列表|無序列表","markdown","例如|比如|如下|像这样|像這樣","格式|的|在|回答中|回复中|回覆中|请|請",true},
        {"उपयोग करें|प्रयोग करें|प्रस्तुत करें|लिखें|लिखिए","बुलेट पॉइंट्स|बुलेट पॉइंट|बुलेट बिंदु|बुलेट सूची","मार्कडाउन|markdown","उदाहरण के लिए|जैसे|इस प्रकार","कृपया|के|का|की|में|प्रारूप|प्रारूप में|का उपयोग|उत्तर|जवाब",false}
    };
    const char*colon=raw;while(*colon&&colon-raw<400&&*colon!='\n'&&*colon!='\r'&&*colon!=':'&&!at(colon,"："))colon++;
    if((*colon!=':'&&!at(colon,"："))||colon==raw||colon-raw>=400)return NULL;
    char*fold=chat_uc_map(raw,(size_t)(colon-raw),UC_TO_FOLD);if(!fold)return NULL;
    bool recognized=false;
    for(size_t l=0;l<sizeof g/sizeof *g&&!recognized;l++){
        const G*x=g+l;const char*p=fold;unsigned flags=0;bool fail=false;
        for(unsigned tokens=0;*p&&tokens<24;tokens++){
            while(isspace((unsigned char)*p)||*p==','||at(p,"，"))p+=at(p,"，")?3:1;
            if(!*p)break;
            const char*best=NULL;unsigned role=0;
            const char*const options[]={x->verb,x->noun,x->format,x->example,x->glue};
            for(unsigned j=0;j<5;j++){const char*z=flex_take(p,options[j],x->joined);if(z&&(!best||z>best)){best=z;role=1u<<j;}}
            if(!best){fail=true;break;}
            if((flags&8u)&&role!=16u){fail=true;break;}
            flags|=role;p=best;
        }
        if(!fail&&!*p&&(flags&15u)==15u)recognized=true;
    }
    free(fold);if(!recognized)return NULL;
    const char*p=colon+(*colon==':'?1:3);
    while(*p==' '||*p=='\t'||*p=='\r')p++;
    if(*p!='\n')return NULL;
    size_t count=0;const char*end=p;
    while(*p=='\n'&&count<16){
        const char*q=p+1;while(*q==' '||*q=='\t')q++;
        if((*q!='*'&&*q!='-'&&*q!='+')||q[1]!=' ')break;
        q+=2;const char*z=q;while(*z&&*z!='\n'&&*z!='\r')z++;
        if(z==q||z-q>512)return NULL;
        count++;end=z;if(*z=='\r')z++;p=z;
    }
    return count>=2?end:NULL;
}
/* An explicit terminal-clause pair delimits a literal even when
 * the required ending contains sentence punctuation. Interpret the
 * paired prohibition as part of the same serialization operation. */
static bool boundary_terminal_clause(const char*raw);
static const char *paired_ending(const char*raw,OutContract*c){
    /* The terminal operation must begin in an explicit response
       directive. Fast negative filter; the full language grammar
       remains the acceptance test. */
    if(!(at(raw,"finish ")||at(raw,"end ")||at(raw,"your ")||at(raw,"the ")||
         at(raw,"terminez ")||at(raw,"termine ")||at(raw,"finissez ")||at(raw,"concluez ")||at(raw,"votre ")||at(raw,"la ")||
         at(raw,"termina ")||at(raw,"finaliza ")||at(raw,"concluye ")||at(raw,"finalice ")||at(raw,"tu ")||at(raw,"concludi ")||
         at(raw,"finalize ")||at(raw,"conclua ")||at(raw,"a ")||at(raw,"sua ")||
         (unsigned char)*raw>=128))return NULL;
    const char *quote=NULL;
    for(const char*p=raw;*p&&p-raw<=768;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
        size_t w=control_quote(raw,p,&quote);if(w){p+=w;continue;}
        size_t sep=(*p=='.'||*p=='!'||*p=='?')?1:at(p,"。")||at(p,"।")||at(p,"！")||at(p,"？")?3:0;
        if(!sep){p++;continue;}
        const char*tail=p+sep;while(isspace((unsigned char)*tail))tail++;
        if(!*tail){p+=sep;continue;}
        const char*end=tail;while(*end&&end-tail<=200&&*end!='\n'&&*end!='.'&&*end!='!'&&*end!='?'&&!at(end,"。")&&!at(end,"।")&&!at(end,"！")&&!at(end,"？"))end++;
        if(end==tail||end-tail>200){p+=sep;continue;}
        char *test=chat_slice(tail,(size_t)(end-tail));bool terminal=test&&boundary_terminal_clause(test);free(test);
        if(!terminal){p+=sep;continue;}
        char*head=chat_slice(raw,(size_t)(p-raw));if(!head)return NULL;
        OutContract h={0};bool ok=response_boundary(&h,head)&&h.suffix;free(head);
        if(ok)ok=contract_merge(c,&h);
        contract_free(&h);
        if(!ok)return NULL;
        if(*end=='.'||*end=='!'||*end=='?')end++;else if(at(end,"。")||at(end,"।")||at(end,"！")||at(end,"？"))end+=3;
        return end;
    }
    return NULL;
}
static bool compound_layout_control(const char *input,OutContract *c,const char **left,const char **right){
    const char *quote=NULL;
    for(const char *p=input;*p;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
        size_t w=control_quote(input,p,&quote);if(w){p+=w;continue;}
        if(p==input||isspace((unsigned char)p[-1])||(p-input>=3&&(!memcmp(p-3,"。",3)||!memcmp(p-3,"।",3)))){
            const char *ending=paired_ending(p,c);if(ending){*left=p;*right=ending;return true;}
            char marker[4];const char *end=divider_clause(p,marker);
            if(end){
                OutRule r={OS_ALL,OM_PARA_DIVIDER,0,marker,{1,1,true}};
                *left=p;*right=end;return rule_insert(c,&r,false);
            }
            const char *q=p;size_t n=0;
            const char *const repeat_forms[]={
                "First repeat the request word for word without change, then give your answer (1. do not say any words or characters before repeating the request; 2. the request you need to repeat does not include this sentence)",
                "Repeat my request verbatim before answering",
                "Repeat the request word for word before answering"
            };
            for(size_t j=0;j<sizeof repeat_forms/sizeof *repeat_forms;j++)if(at(q,repeat_forms[j])){
                const char *end=q+strlen(repeat_forms[j]);if(*end=='.')end++;
                if(*end&&!isspace((unsigned char)*end))continue;
                ChatBuf b={0};cb_addn(&b,input,(size_t)(q-input));cb_add(&b,end);
                char *raw=chat_trim(b.s?b.s:"");free(b.s);if(!raw)return false;
                if(!*raw){free(raw);continue;}
                c->prefix=raw;c->handled=true;*left=q;*right=end;return true;
            }
            const char*repeated=repeat_request_span(q);
            if(repeated&&(*repeated==0||isspace((unsigned char)*repeated)||(repeated-q>=3&&(!memcmp(repeated-3,"。",3)||!memcmp(repeated-3,"।",3))))){
                ChatBuf b={0};cb_addn(&b,input,(size_t)(q-input));cb_add(&b,repeated);
                char*raw=chat_trim(b.s?b.s:"");free(b.s);if(!raw)return false;
                if(*raw){c->prefix=raw;c->handled=true;*left=q;*right=repeated;return true;}free(raw);
            }
            const char*sample=bullet_illustration_span(q);
            if(sample){c->bullets=c->handled=true;*left=q;*right=sample;return true;}
            if(at(q,"your response must have ")){
                q+=strlen("your response must have ");
                const char *lead=" sections. Mark the beginning of each section with ";
                if(quantity(&q,&n)&&n&&n<=64&&at(q,lead)){
                    q+=strlen(lead);const char *z=find(q," X, such as:\n");
                    if(z&&z>q&&z-q<=64&&!memchr(q,'\n',(size_t)(z-q))){
                        char *marker=chat_slice(q,(size_t)(z-q));if(!marker)return false;
                        /* Explicitly bracketed example bodies are placeholders.
                           Parse sequential sample indices and bounded body lines,
                           independent of the literal words of the illustration. */
                        const char *q=z+strlen(" X, such as:\n"),*end=q;
                        size_t count=0;
                        while(count<64){
                            size_t ml=strlen(marker);
                            if(strncmp(q,marker,ml)||q[ml]!=' ')break;
                            const char *num=q+ml+1;size_t index=0;
                            if(!quantity(&num,&index)||index!=count+1||*num!='\n'||num[1]!='[')break;
                            const char *body=num+2,*last=body;
                            while(*last&&*last!=']'&&*last!='\n'&&last-body<=512)last++;
                            if(*last!=']'||last==body||last-body>512)break;
                            count++;end=last+1;
                            if(*end!='\n')break;
                            q=end+1;
                        }
                        if(count>=2&&(!*end||isspace((unsigned char)*end)||*end=='.')){
                            OutRule r={OS_ALL,OM_SECTION,0,marker,{n,n,true}};
                            bool ok=rule_insert(c,&r,false);*left=p;*right=end;
                            if(**right=='.')(*right)++;
                            free(marker);return ok;
                        }
                        free(marker);
                    }
                }
            }
        }
        if(*p==':'||at(p,"："))break;
        p++;
    }
    return true;
}
/* Orthographic separation is independent of the reply language. In
 * Cyrillic, Greek and Indic scripts a sentence boundary must not join
 * two retained clauses into a single lexical token. */
static bool contract_spaced_script(const char *input){
    const char *p=input,*z=p+strlen(p);
    while(p<z){uint32_t cp=chat_uc_next(&p,z);
        if((cp>=0x0370&&cp<=0x052f)||(cp>=0x0900&&cp<=0x0dff))return true;
    }
    return false;
}
static bool boundary_terminal_clause(const char*raw){
    static const char*const whole[]={
        "no other words should follow this phrase","no words should follow this phrase","no text should follow this phrase","do not add any text after this phrase","do not write anything after this phrase","nothing should follow this phrase",
        "aucun autre mot ne doit suivre cette phrase","aucun mot ne doit suivre cette phrase","n'ajoutez aucun texte après cette phrase","ne mettez rien après cette phrase","rien ne doit suivre cette phrase",
        "no debe haber más palabras después de esta frase","ninguna otra palabra debe seguir a esta frase","no añadas nada después de esta frase","no agregues ningún texto después de esta frase",
        "nessun'altra parola deve seguire questa frase","nessuna altra parola deve seguire questa frase","non aggiungere nulla dopo questa frase","non aggiungere testo dopo questa frase",
        "nenhuma outra palavra deve seguir esta frase","não deve haver outras palavras após esta frase","não adicione nada depois desta frase","não escreva nada após esta frase",
        "после этой фразы не должно быть других слов","никакие другие слова не должны следовать за этой фразой","не добавляйте ничего после этой фразы",
        "此短语后不得有其他文字","这句话之后不应有其他文字","不要在此短语之后添加任何内容","请勿在此短语后添加任何文字",
        "इस वाक्यांश के बाद कोई अन्य शब्द नहीं होना चाहिए","इस वाक्यांश के बाद कुछ भी न लिखें","इस वाक्यांश के बाद कोई शब्द न जोड़ें",
        "この語句の後に他の語を続けないでください","この語句の後に何も追加しないでください"
    };
    char*fold=chat_uc_map(raw,strlen(raw),UC_TO_FOLD);if(!fold)return false;
    clean(fold);bool yes=false;
    for(size_t j=0;j<sizeof whole/sizeof *whole&&!yes;j++)yes=chat_equal(fold,whole[j]);
    free(fold);return yes;
}
static bool contract_parse_plain(const char *input,OutContract *c){

    *c=(OutContract){0};c->english=chat_is_english(input);
    const char *left=NULL,*right=NULL;
    if(!compound_layout_control(input,c,&left,&right)){contract_free(c);return false;}
    if(left){
        ChatBuf rest={0};cb_addn(&rest,input,(size_t)(left-input));cb_add(&rest,right);
        char *remaining=chat_trim(rest.s?rest.s:"");free(rest.s);if(!remaining){contract_free(c);return false;}
        if(!*remaining){free(remaining);c->owner=1;c->deictic=true;c->status_owner=true;return true;}
        /* A retained discourse connective is not a content request.
           A paired terminal format directive may own the prior reply. */
        if(c->suffix){
            static const char*const add[]={"also","also,","additionally","additionally,","in addition","in addition,","furthermore","furthermore,","de plus","de plus,","además","además,","inoltre","inoltre,","além disso","além disso,","кроме того","кроме того,","此外","此外，","另外","另外，","इसके अलावा","इसके अलावा,"};
            for(size_t i=0;i<sizeof add/sizeof *add;i++)if(chat_equal(remaining,add[i])){free(remaining);c->owner=1;c->deictic=true;c->status_owner=true;c->additive=true;return true;}
            if(chat_equal(remaining,"please")){free(remaining);c->owner=1;c->deictic=true;c->status_owner=true;return true;}
        }
        OutContract more={0};bool ok=contract_parse_plain(remaining,&more);
        if(ok&&more.owner){c->owner=more.owner;c->deictic=more.deictic;c->status_owner=more.status_owner;c->additive=more.additive;}
        if(ok)ok=contract_merge(c,&more);
        c->unparsed_constraint|=more.unparsed_constraint;
        if(ok&&!c->owner){c->request=more.request?chat_dup(more.request):chat_dup(remaining);ok=c->request!=NULL;}
        free(remaining);contract_free(&more);if(!ok)contract_free(c);return ok;
    }
    if(previous_contract(input,c))return true;
    if(!eligible(input))return true;
    char *parts[64]={0};size_t n=contract_sentences(input,parts,64);if(!n)return true;
    ChatBuf b={0};bool ok=true;size_t kept=0;
    bool spaced=c->english||contract_spaced_script(input);
    bool artifact=artifact_head(parts[0]);
    for(size_t i=0;i<n;i++){
        /* An entire standalone control clause can be detached. A suffix
           can be detached only when its complete syntax is recognized. */
        bool deictic=at(parts[i],"it must ")||at(parts[i],"it should ");
        /* With a non-artifact antecedent the condition is semantically
           unresolved. Retain its original text; never silently claim the
           combined request was fulfilled. */
        if(i>0&&deictic&&!artifact){c->unparsed_constraint=true;c->handled=true;}
        if(i>0&&c->json&&(chat_equal(parts[i],"You can use markdown ticks such as ```.")||chat_equal(parts[i],"You can use markdown ticks such as ```"))){free(parts[i]);continue;}
        if(i>0&&c->suffix&&boundary_terminal_clause(parts[i])){free(parts[i]);continue;}
        if(i>0&&(!deictic||artifact)&&clauses(c,parts[i],0)){free(parts[i]);continue;}
        if(i>0){
            const char *const controls[]={"respond ","answer in ","your response ","the response ","your answer ","the answer ","the text must ","format your ","wrap your ","start with ","end with ","include the word ","include the phrase ","include the letter ","do not use the word ","do not use the letter ","avoid the word ","use exactly ","use at least ","use at most ","回答は","回答を","必ず"};
            bool unknown=(deictic&&artifact)||assurance_body(parts[i])!=parts[i];for(size_t j=0;j<sizeof(controls)/sizeof(*controls);j++)if(at(parts[i],controls[j])){unknown=true;break;}
            if(!unknown&&(at(parts[i],"each ")||at(parts[i],"every "))){
                const char *t=parts[i]+(at(parts[i],"each ")?5:6);
                const char *const scopes[]={"sentence ","paragraph ","line ","list item ","bullet point ","item "};
                for(size_t j=0;j<sizeof(scopes)/sizeof(*scopes);j++)if(at(t,scopes[j])&&(at(t+strlen(scopes[j]),"must ")||at(t+strlen(scopes[j]),"should ")))unknown=true;
            }
            if(unknown){c->unparsed_constraint=true;c->handled=true;free(parts[i]);continue;}
        }
        char *s=parts[i];
        if(!artifact_modifier(c,s)||!suffix_control(c,s))ok=false;
        if(*s){if(kept++)cb_add(&b,spaced?" ":"");cb_add(&b,s);}
        free(s);
    }
    if(c->handled&&kept){c->request=cb_take(&b);ok=ok&&c->request&&*c->request;}
    else{free(b.s);contract_free(c);}
    if(!ok)contract_free(c);
    return ok;
}
/* Compose outer controls with one explicitly scoped content parser. A
 * source question uses the plain parser, not recursive source ownership. */
static bool parse_with_prefix(const char *input,OutContract *c,
                              bool (*parse)(const char *,OutContract *)){
    *c=(OutContract){0};c->english=chat_is_english(input);
    const char *body=input;OutContract prefix={0};
    if(!prefix_controls(input,&prefix,&body)){contract_free(&prefix);return false;}
    if(body==input)return parse(input,c);
    OutContract parsed={0};
    if(!parse(body,&parsed)){contract_free(&prefix);return false;}
    if(parsed.owner){contract_free(&prefix);contract_free(&parsed);return parse(input,c);}
    bool ok=contract_merge(&prefix,&parsed);prefix.unparsed_constraint|=parsed.unparsed_constraint;
    prefix.english=chat_is_english(body);
    if(ok){prefix.request=parsed.request?parsed.request:chat_dup(body);parsed.request=NULL;ok=prefix.request!=NULL;}
    contract_free(&parsed);
    if(!ok){contract_free(&prefix);return false;}
    *c=prefix;return true;
}
static bool question_contract(const char *input,const char *question,OutContract *c){
    char *q=chat_trim(question);if(!q)return false;
    OutContract h={0};bool ok=parse_with_prefix(q,&h,contract_parse_plain);free(q);
    if(!ok)return false;
    if(!h.handled||!h.request||h.owner){contract_free(&h);*c=(OutContract){0};return true;}
    ChatBuf b={0};cb_addn(&b,input,(size_t)(question-input));cb_add(&b,h.english?" ":"");cb_add(&b,h.request);
    char *joined=cb_take(&b);if(!joined){contract_free(&h);return false;}
    free(h.request);h.request=joined;*c=h;return true;
}
static bool contract_parse_body(const char *input,OutContract *c){
    /* The multi-source question is an opaque operand, not a standalone
       output instruction. Standing formatting is evaluated on the final
       result by the aggregate reader. */
    if(content_question_mode(input,NULL,NULL,NULL)!=CONTENT_NONE){*c=(OutContract){0};return true;}
    const char *q=passage_question_payload(input);if(q)return question_contract(input,q,c);
    NamedReferenceRequest nr=named_reference_parse(input);
    if(nr.kind!=NR_NONE){if(nr.valid&&nr.kind==NR_ASK)return question_contract(input,nr.payload,c);*c=(OutContract){0};return true;}
    ReferenceRequest ref=reference_parse(input);if(ref.kind==REF_ASK)return question_contract(input,ref.payload,c);
    OutContract structure={0};const char *left=NULL,*right=NULL;
    if(!compound_layout_control(input,&structure,&left,&right)){contract_free(&structure);return false;}
    contract_free(&structure);
    if(left)return contract_parse_plain(input,c);
    const char *const source_writes[]={"write ","draft ","compose ","prepare ","create ","generate ","produce ","summarize ","paraphrase ","rewrite ","turn ","以下の","次の","メモから","資料から"};
    const char *a=input;if(at(a,"please "))a+=7;
    bool write=false;for(size_t i=0;i<sizeof(source_writes)/sizeof(*source_writes);i++)if(at(a,source_writes[i])){write=true;break;}
    if(write){
        const char *stop=NULL,*quote=NULL;
        for(const char *p=input;*p;){
            if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else if(*p=='\\'&&p[1])p+=2;else p++;continue;}
            size_t w=control_quote(input,p,&quote);if(w){p+=w;continue;}
            if((*p==':'&&(!p[1]||isspace((unsigned char)p[1])))||at(p,"：")){stop=p;break;}
            if(*p=='\n')break;
            p++;
        }
        if(stop&&stop>input){
            char *head=chat_slice(input,(size_t)(stop-input));if(!head)return false;
            OutContract h={0};bool ok=contract_parse_plain(head,&h);free(head);
            if(!ok)return false;
            if(h.handled&&h.request){
                ChatBuf b={0};cb_add(&b,h.request);cb_add(&b,stop);char *joined=cb_take(&b);
                if(!joined){contract_free(&h);return false;}free(h.request);h.request=joined;*c=h;return true;
            }
            contract_free(&h);
        }
    }
    return contract_parse_plain(input,c);
}

bool contract_parse(const char *input,OutContract *c){
    return parse_with_prefix(input,c,contract_parse_body);
}

/* Direct session control is distinct from a request about prior output.
 * The governed body must be an entire parsed constraint, never a
 * substring of supplied material. Session policy and one-shot override
 * are recognized at the outer request boundary only. */
void standing_request_free(StandingRequest *r){contract_free(&r->change);free(r->request);*r=(StandingRequest){0};}
bool standing_request(const char *input,StandingRequest *r){
    *r=(StandingRequest){0};r->english=chat_is_english(input);
    char *raw=chat_trim(input);if(!raw)return false;
    const char *a=raw;if(at(a,"please "))a+=7;
    const char *const once[]={"for this answer only:","for this answer only,","for this response only:","for this response only,","今回の回答だけ：","今回だけ：","今回だけ、"};
    for(size_t j=0;j<sizeof(once)/sizeof(*once);j++)if(at(a,once[j])){
        r->request=chat_trim(a+strlen(once[j]));free(raw);
        if(!r->request)return false;
        r->kind=*r->request?STANDING_ONCE:STANDING_INVALID;return true;
    }
    clean(raw);
    if(chat_equal(a,"clear the standing response format")||chat_equal(a,"clear standing response format")||chat_equal(a,"reset the standing response format")||chat_equal(a,"継続出力条件を解除")||chat_equal(a,"継続出力条件を解除して")){r->kind=STANDING_CLEAR;free(raw);return true;}
    if(chat_equal(a,"cancel the temporary response format")||chat_equal(a,"clear the temporary response format")||chat_equal(a,"一時出力条件を解除")||chat_equal(a,"一時出力条件を解除して")){r->kind=STANDING_CANCEL_TEMP;free(raw);return true;}
    if(chat_equal(a,"what standing response format is active")||chat_equal(a,"show the standing response format")||chat_equal(a,"継続出力条件を確認")||chat_equal(a,"継続出力条件を表示して")){r->kind=STANDING_STATUS;free(raw);return true;}
    const char *const replace[]={"replace the standing response format with ","継続出力条件をこれに変更：","継続出力条件を変更："};
    const char *const add[]={"add to the standing response format:","継続出力条件に追加："};
    const char *const remove[]={"remove from the standing response format:","remove the following standing condition:","継続出力条件から削除："};
    const char *const scope[]={"from now on,","from now on:","for this conversation,","for this conversation:","for all future answers,","for all future responses,","always ","for the rest of this conversation,","from this point onward,","今後は、","今後は","以降は、","以降は","この会話では、","この会話では"};
    bool explicit_control=false,additive=false;const char *body=NULL;
    /* Finite lifetime is counted in accepted top-level content answers,
       not control acknowledgements or internal workflow steps. */
    const char *duration=at(a,"for the next ")?a+13:at(a,"次の")?a+strlen("次の"):NULL;
    if(duration){
        const char *p=duration;size_t count=0;
        if(quantity(&p,&count)){
            const char *const bounds[]={" successful answers,"," successful answer,"," answers,"," answer,"," responses,"," response,"," successful answers:"," answers:"," responses:","回の回答は、","回の回答は","回答は、","回答は"};
            for(size_t j=0;j<sizeof(bounds)/sizeof(*bounds);j++)if(at(p,bounds[j])){
                body=p+strlen(bounds[j]);r->kind=STANDING_TEMPORARY;r->remaining=count;explicit_control=true;break;
            }
        }
        if(body&&!r->remaining){r->kind=STANDING_INVALID;free(raw);return true;}
    }
    if(!body)for(size_t j=0;j<sizeof(replace)/sizeof(*replace);j++)if(at(a,replace[j])){body=a+strlen(replace[j]);r->kind=STANDING_REPLACE;explicit_control=true;break;}
    if(!body)for(size_t j=0;j<sizeof(add)/sizeof(*add);j++)if(at(a,add[j])){body=a+strlen(add[j]);r->kind=STANDING_CHANGE;explicit_control=additive=true;break;}
    if(!body)for(size_t j=0;j<sizeof(remove)/sizeof(*remove);j++)if(at(a,remove[j])){body=a+strlen(remove[j]);r->kind=STANDING_REMOVE;explicit_control=true;break;}
    if(!body)for(size_t j=0;j<sizeof(scope)/sizeof(*scope);j++)if(at(a,scope[j])){body=a+strlen(scope[j]);r->kind=STANDING_CHANGE;break;}
    if(!body){free(raw);return true;}
    while(isspace((unsigned char)*body))body++;
    if(at(body,"also ")){additive=true;body+=5;}else if(at(body,"additionally ")){additive=true;body+=13;}
    if(r->kind==STANDING_REMOVE){
        static const struct {const char *en,*ja;int axis;} axis[]={{"sentence count","文数",OUT_SENTENCES},{"paragraph count","段落数",OUT_PARAGRAPHS},{"word count","語数",OUT_WORDS},{"character count","文字数",OUT_CHARACTERS},{"line count","行数",OUT_LINES},{"item count","項目数",OUT_ITEMS},{"bullet count","箇条書き数",OUT_BULLETS},{"numbered item count","番号付き項目数",OUT_NUMBERED},{"uppercase word count","大文字語数",OUT_UPPER_WORDS},{"lowercase word count","小文字語数",OUT_LOWER_WORDS},{"letter count","英字数",OUT_LETTERS},{"digit count","数字数",OUT_DIGITS}};
        for(size_t j=0;j<sizeof(axis)/sizeof(*axis);j++)if(chat_equal(body,axis[j].en)||chat_equal(body,axis[j].ja)){r->change.range[axis[j].axis]=(OutRange){0,SIZE_MAX,true};r->change.handled=true;r->change.english=r->english;free(raw);return true;}
        if(chat_equal(body,"prefix")||chat_equal(body,"冒頭条件")){r->change.prefix=chat_dup("");r->change.handled=true;r->change.english=r->english;free(raw);return r->change.prefix!=NULL;}
        if(chat_equal(body,"suffix")||chat_equal(body,"末尾条件")){r->change.suffix=chat_dup("");r->change.handled=true;r->change.english=r->english;free(raw);return r->change.suffix!=NULL;}
    }
    if(reset_surface(body)||chat_equal(body,"書式なしで答えて")||chat_equal(body,"answer without formatting")){
        if(r->kind==STANDING_TEMPORARY){r->change.handled=true;r->change.reset=true;free(raw);return true;}
        r->kind=r->kind==STANDING_REMOVE?STANDING_INVALID:STANDING_CLEAR;free(raw);return true;
    }
    bool ok=contract_controls(body,&r->change);
    if(ok&&(r->change.unparsed_constraint||!contract_predicates(&r->change))){
        /* A future-time statement is not necessarily a response
         * instruction. Only explicit control syntax is intercepted. */
        const char *const leads[]={"respond ","answer ","use ","write your ","format ","include ","avoid ","do not use ","wrap your ","start with ","end with ","your response ","your answer ","each ","every ","回答は","応答は","回答を","箇条書き","番号付き","JSON","英字を","英字は","読点を","冒頭を","末尾を"};
        for(size_t j=0;j<sizeof(leads)/sizeof(*leads);j++)if(at(body,leads[j]))explicit_control=true;
        contract_free(&r->change);r->kind=explicit_control?STANDING_INVALID:STANDING_NONE;
    }else if(ok)r->change.additive=additive;
    free(raw);if(!ok)standing_request_free(r);return ok;
}
static bool describe_range(ChatBuf*b,const OutRange*r){
    if(r->min==r->max)return cb_fmt(b,"=%zu",r->min);
    if(r->max==SIZE_MAX)return cb_fmt(b,">=%zu",r->min);
    return cb_fmt(b,"%zu..%zu",r->min,r->max);
}
bool contract_description(const OutContract*c,ChatBuf*b,bool english){
    static const char *const en_units[]={"sentences","paragraphs","words","characters","bullets","lines","numbered items","items","uppercase words","lowercase words","letters","digits","titles","highlighted sections","placeholders"};
    static const char *const jp_units[]={"文数","段落数","語数","文字数","箇条書き数","行数","番号付き項目数","項目数","大文字語数","小文字語数","英字数","数字数","表題数","強調箇所数","差込欄数"};
    bool ok=cb_add(b,english?"Response predicates:":"応答条件：");
    if(ok&&!contract_predicates(c))return cb_add(b,english?" none":" なし");
    for(size_t j=0;j<OUT_UNITS&&ok;j++)if(c->range[j].active)ok=cb_fmt(b,"\n%s ",english?en_units[j]:jp_units[j])&&describe_range(b,&c->range[j]);
    const struct{bool active;const char *en,*ja;} flags[]={{c->json,"JSON","JSON形式"},{c->quoted,"double quotation boundary","二重引用符境界"},{c->no_comma,"no commas","読点なし"},{c->bullets,"bullet points","箇条書き"},{c->numbered,"numbered list","番号付きリスト"},{c->uppercase,"uppercase","大文字"},{c->lowercase,"lowercase","小文字"}};
    for(size_t j=0;j<sizeof(flags)/sizeof(*flags)&&ok;j++)if(flags[j].active)ok=cb_fmt(b,"\n%s",english?flags[j].en:flags[j].ja);
    if(ok&&c->prefix)ok=cb_fmt(b,english?"\nstart [%zu bytes]: %s":"\n冒頭 [%zu bytes]：%s",strlen(c->prefix),c->prefix);
    if(ok&&c->suffix)ok=cb_fmt(b,english?"\nend [%zu bytes]: %s":"\n末尾 [%zu bytes]：%s",strlen(c->suffix),c->suffix);
    static const char *const scope[]={"all","sentence","paragraph","line","item"};
    static const char *const measure[]={"unit","word","text","character","prefix","suffix","section","postscript","indexed paragraph start","paragraph divider"};
    for(size_t j=0;j<c->rule_count&&ok;j++){
        const OutRule*r=&c->rules[j];if((unsigned)r->scope>=sizeof(scope)/sizeof(*scope)||(unsigned)r->measure>=sizeof(measure)/sizeof(*measure))return false;
        ok=cb_fmt(b,"\n%s/%s/%d [%zu bytes]: %s ",scope[r->scope],measure[r->measure],r->unit,r->literal?strlen(r->literal):0,r->literal?r->literal:"")&&describe_range(b,&r->range);
    }
    return ok;
}
