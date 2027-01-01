/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Form measurement and realization use the same span model. A realization
 * may regroup complete meaning-bearing spans, but never delete, fabricate
 * or duplicate those spans to manufacture a numerical score. */
typedef struct {const char *a,*z;} Span;
typedef struct {Span *v;size_t n,cap;} Spans;
typedef struct {Spans scope[OS_ITEM+1];size_t bullets,numbered,dividers;bool limited;} FormIndex;
#define FORM_SPANS 4096
#define FORM_ATOMS 128
#define FORM_GROUPS 64
#define FORM_BUDGET 20000
static bool starts(Span s,const char *p){size_t n=strlen(p);return (size_t)(s.z-s.a)>=n&&!memcmp(s.a,p,n);}
static bool ends(Span s,const char *p){size_t n=strlen(p);return (size_t)(s.z-s.a)>=n&&!memcmp(s.z-n,p,n);}
static Span trim(Span s){
    while(s.a<s.z){const char *p=s.a;if(!(chat_uc_flags(chat_uc_next(&p,s.z))&UC_SPACE))break;s.a=p;}
    while(s.a<s.z){const char *p=s.z-1;while(p>s.a&&((unsigned char)*p&0xc0)==0x80)p--;const char *q=p;
        if(!(chat_uc_flags(chat_uc_next(&q,s.z))&UC_SPACE))break;
        s.z=p;
    }
    return s;
}
static bool push(Spans *s,Span part,bool *limited){
    part=trim(part);if(part.a==part.z)return true;
    if(s->n==FORM_SPANS){*limited=true;return true;}
    if(s->n==s->cap){size_t cap=s->cap?s->cap*2:16;Span *p=realloc(s->v,cap*sizeof(*p));if(!p)return false;s->v=p;s->cap=cap;}
    s->v[s->n++]=part;return true;
}
static void index_free(FormIndex *i){for(size_t k=0;k<=OS_ITEM;k++)free(i->scope[k].v);*i=(FormIndex){0};}
static int item_kind(Span line,const char **body){
    Span t=trim(line);*body=t.a;
    if(starts(t,"- ")||starts(t,"* ")||starts(t,"+ ")){*body=t.a+2;return 1;}
    if(starts(t,"• ")){*body=t.a+strlen("• ");return 1;}
    const char *p=t.a;while(p<t.z&&isdigit((unsigned char)*p))p++;
    if(p>t.a&&p+1<t.z&&(*p=='.'||*p==')')&&p[1]==' '){*body=p+2;return 2;}
    return 0;
}
static bool ascii_token(unsigned char c){return isalnum(c)||c=='_'||c=='\''||c>=128;}
/* A period inside a decimal, abbreviation, initial, URL, or ordinal
 * marker is not a sentence boundary. Surface sentences are otherwise
 * punctuation-delimited, with a residual nonempty fragment as one unit. */
static bool dotted(Span full,const char *p){
    if(p+1<full.z){const char *next=p+1;uint32_t cp=chat_uc_next(&next,full.z);
        if(!(chat_uc_flags(cp)&UC_SPACE)&&cp!='"'&&cp!='\''&&cp!=')'&&cp!=']'&&cp!=0x201d&&cp!=0x300d&&cp!=0x300f)return true;}
    const char *a=p;while(a>full.a&&isalpha((unsigned char)a[-1]))a--;
    size_t n=(size_t)(p-a);
    const char *const abbr[]={"Mr","Mrs","Ms","Dr","Prof","Sr","Jr","St","vs","etc","e.g","i.e","No","Fig"};
    if(p+1<full.z){
        for(size_t i=0;i<sizeof(abbr)/sizeof(*abbr);i++){
            size_t m=strlen(abbr[i]);if(m<=(size_t)(p-full.a)&&!memcmp(p-m,abbr[i],m)&&(p-m==full.a||!ascii_token((unsigned char)p[-(ptrdiff_t)m-1])))return true;
        }
        if(n==1&&isupper((unsigned char)*a)){
            const char *before=a;while(before>full.a&&isspace((unsigned char)before[-1]))before--;
            /* A single-letter SI/unit symbol follows a quantity, not a
             * person's initial. The following full stop may terminate it. */
            if(before==full.a||!isdigit((unsigned char)before[-1]))return true;
        }
    }
    return false;
}
static bool sentence_spans(Span full,Spans *out,bool *limited){
    const char *a=full.a;
    for(const char *p=a;p<full.z;){
        const char *q=p;uint32_t cp=chat_uc_next(&q,full.z);
        bool stop=cp=='!'||cp=='?'||cp==0x3002||cp==0xff01||cp==0xff1f||cp==0x061f||cp==0x0964||cp==0x0965||(cp=='.'&&!dotted(full,p));
        if(stop){
            while(q<full.z){
                const char *r=q;uint32_t next=chat_uc_next(&r,full.z);
                if(next=='!'||next=='?'||next=='.'||next=='"'||next=='\''||next==')'||next==']'||next==0x201d||next==0x300d||next==0x300f||next==0xff01||next==0xff1f||next==0x3002||next==0x061f||next==0x0964||next==0x0965)q=r;else break;
            }
            if(!push(out,(Span){a,q},limited))return false;
            a=q;
        }else if(cp=='\n'){
            /* Blank lines delimit residual fragments; ordinary single
             * newlines in prose are wrapping, not sentence punctuation. */
            const char *r=q;while(r<full.z&&(*r==' '||*r=='\t'||*r=='\r'))r++;
            if(r<full.z&&*r=='\n'){if(!push(out,(Span){a,p},limited))return false;a=r+1;q=r+1;}
        }
        p=q;
    }
    return push(out,(Span){a,full.z},limited);
}
static bool divider_line(Span s){
    return s.z-s.a==3&&(starts(s,"***")||starts(s,"---")||starts(s,"___"));
}
static bool index_build(Span full,FormIndex *i){
    *i=(FormIndex){0};bool ok=push(&i->scope[OS_ALL],full,&i->limited);
    const char *paragraph=NULL,*last=NULL;
    for(const char *a=full.a;a<full.z&&ok;){
        const char *z=a,*after=a;
        while(z<full.z){after=z;uint32_t cp=chat_uc_next(&after,full.z);if(cp=='\n'||cp=='\r'||cp==0x2028||cp==0x2029)break;z=after;}
        if(z==full.z)after=z;else if(*z=='\r'&&after<full.z&&*after=='\n')after++;
        Span line=trim((Span){a,z});
        if(divider_line(line)){
            i->dividers++;
            if(paragraph){ok=push(&i->scope[OS_PARAGRAPH],(Span){paragraph,last},&i->limited);paragraph=last=NULL;}
            ok=ok&&push(&i->scope[OS_LINE],line,&i->limited);
        }else if(line.a==line.z){
            if(paragraph){ok=push(&i->scope[OS_PARAGRAPH],(Span){paragraph,last},&i->limited);paragraph=last=NULL;}
        }else{
            if(!paragraph)paragraph=line.a;
            last=line.z;
            ok=push(&i->scope[OS_LINE],line,&i->limited);
            const char *body=NULL;int kind=item_kind(line,&body);
            if(kind){i->bullets+=kind==1;i->numbered+=kind==2;ok=ok&&push(&i->scope[OS_ITEM],(Span){body,line.z},&i->limited);}
        }
        a=after;
    }
    if(ok&&paragraph)ok=push(&i->scope[OS_PARAGRAPH],(Span){paragraph,last},&i->limited);
    /* List item markers are not sentence content. For normal paragraphs
       all original text is retained for the subsequent structural checks. */
    if(ok&&i->scope[OS_ITEM].n&&i->scope[OS_ITEM].n==i->scope[OS_LINE].n){
        for(size_t j=0;j<i->scope[OS_ITEM].n&&ok;j++)ok=sentence_spans(i->scope[OS_ITEM].v[j],&i->scope[OS_SENTENCE],&i->limited);
    }else if(ok&&i->dividers){
        for(size_t j=0;j<i->scope[OS_PARAGRAPH].n&&ok;j++)ok=sentence_spans(i->scope[OS_PARAGRAPH].v[j],&i->scope[OS_SENTENCE],&i->limited);
    }else if(ok)ok=sentence_spans(full,&i->scope[OS_SENTENCE],&i->limited);
    if(!ok)index_free(i);
    return ok;
}
static bool comma_cp(uint32_t cp){return cp==','||cp==0x3001||cp==0xff0c||cp==0x060c;}
static bool has_comma(const char *s){
    const char *z=s+strlen(s);
    while(s<z)if(comma_cp(chat_uc_next(&s,z)))return true;
    return false;
}
static bool metric_valid(int unit,bool words_ok,bool letters_ok,bool case_ok){
    if(unit==OUT_WORDS)return words_ok;
    if(unit==OUT_UPPER_WORDS||unit==OUT_LOWER_WORDS)return words_ok&&case_ok;
    if(unit==OUT_LETTERS||unit==OUT_DIGITS)return letters_ok;
    return true;
}
static void lexical_metrics(Span s,size_t v[OUT_UNITS],bool *words_ok,bool *letters_ok,bool *case_ok){
    bool in=false,upper=false,lower=false,title=false;
    *words_ok=*letters_ok=*case_ok=true;
    for(const char *p=s.a;p<s.z;){
        uint32_t c=chat_uc_next(&p,s.z);unsigned f=chat_uc_flags(c);v[OUT_CHARACTERS]++;
        v[OUT_LETTERS]+=(f&UC_LETTER)!=0;v[OUT_DIGITS]+=(f&UC_DECIMAL)!=0;
        if((f&UC_LETTER)&&chat_uc_needs_word_segmentation(c))*words_ok=false;
        bool word=(f&(UC_LETTER|UC_NUMBER))||c=='_'||((f&UC_MARK)&&in)||((c=='\''||c==0x2019)&&in);
        if(word){
            if(!in){in=true;upper=lower=title=false;v[OUT_WORDS]++;}
            upper|=(f&UC_UPPER)!=0;lower|=(f&UC_LOWER)!=0;title|=(f&UC_TITLE)!=0;
        }else if(in){
            v[OUT_UPPER_WORDS]+=upper&&!lower&&!title;v[OUT_LOWER_WORDS]+=lower&&!upper&&!title;in=false;
        }
    }
    if(in){v[OUT_UPPER_WORDS]+=upper&&!lower&&!title;v[OUT_LOWER_WORDS]+=lower&&!upper&&!title;}
}
static size_t marked_spans(Span s,const char *open,const char *close){
    size_t count=0,an=strlen(open),zn=strlen(close);
    for(const char *p=s.a;p<s.z;){
        if((size_t)(s.z-p)<an||memcmp(p,open,an)){p++;continue;}
        const char *a=p+an,*z=a;
        while(z<s.z&&*z!='\n'&&((size_t)(s.z-z)<zn||memcmp(z,close,zn)))z++;
        if(z<s.z&&*z!='\n'){Span t=trim((Span){a,z});if(t.a<t.z)count++;p=z+zn;}else p=a;
    }return count;
}
static void metrics(Span s,const FormIndex *i,size_t v[OUT_UNITS],bool *words_ok,bool *letters_ok,bool *case_ok){
    memset(v,0,OUT_UNITS*sizeof(*v));lexical_metrics(s,v,words_ok,letters_ok,case_ok);
    v[OUT_SENTENCES]=i->scope[OS_SENTENCE].n;v[OUT_PARAGRAPHS]=i->scope[OS_PARAGRAPH].n;
    v[OUT_LINES]=i->scope[OS_LINE].n;v[OUT_BULLETS]=i->bullets;v[OUT_NUMBERED]=i->numbered;v[OUT_ITEMS]=i->scope[OS_ITEM].n;
    v[OUT_TITLES]=marked_spans(s,"<<",">>");v[OUT_HIGHLIGHTS]=marked_spans(s,"*","*")+marked_spans(s,"**","**");v[OUT_PLACEHOLDERS]=marked_spans(s,"[","]");
}
static bool in_range(const OutRange *r,size_t value){return !r->active||(value>=r->min&&value<=r->max);}
static const char *const names[OUT_UNITS]={"sentences","paragraphs","words","characters","bullets","lines","numbered-items","items","uppercase-words","lowercase-words","letters","digits","titles","highlighted-sections","placeholders"};
static const char *const scopes[]={"whole text","each sentence","each paragraph","each line","each item"};
static const char *const matches[]={"unit","word","text","character","prefix","suffix","section","postscript","indexed paragraph start","paragraph divider"};
static bool word_cp(uint32_t c){return (chat_uc_flags(c)&(UC_LETTER|UC_NUMBER|UC_MARK))||c=='_'||c=='\''||c==0x2019;}
static bool word_before(Span s,const char *p){
    if(p==s.a)return false;
    const char *a=p-1;while(a>s.a&&((unsigned char)*a&0xc0)==0x80)a--;
    return word_cp(chat_uc_next(&a,p));
}
static bool word_after(Span s,const char *p){
    if(p==s.z)return false;
    return word_cp(chat_uc_next(&p,s.z));
}
static size_t occurrence(Span s,const char *word,bool boundary){
    size_t n=strlen(word),v=0;if(!n)return 0;
    for(const char *p=s.a;(size_t)(s.z-p)>=n;p++){
        bool equal=true;
        for(size_t k=0;k<n;k++)if(p[k]!=word[k]){equal=false;break;}
        if(equal&&(!boundary||(!word_before(s,p)&&!word_after(s,p+n)))){v++;p+=n-1;}
    }
    return v;
}
static bool paragraph_first(Span p,const char *literal){
    p=trim(p);const char *end=p.a;
    while(end<p.z&&!isspace((unsigned char)*end)&&!strchr(".,?!:'\";",*end))end++;
    if(end==p.a)return false;
    char *a=chat_uc_map(p.a,(size_t)(end-p.a),UC_TO_FOLD),*b=chat_uc_map(literal,strlen(literal),UC_TO_FOLD);
    bool yes=a&&b&&!strcmp(a,b);free(a);free(b);return yes;
}
/* A section is a complete numbered header and a nonempty body. A
 * postscript is a nonempty final paragraph with the requested marker. */
static size_t section_count(Span s,const char *marker){
    size_t n=0;bool body=false;size_t width=strlen(marker);
    for(const char *a=s.a;a<s.z;){
        const char *z=memchr(a,'\n',(size_t)(s.z-a));if(!z)z=s.z;
        Span line=trim((Span){a,z});const char *p=line.a;
        if(starts(line,marker)&&line.z-p>(ptrdiff_t)width&&p[width]==' '){
            p+=width+1;size_t number=0;
            while(p<line.z&&isdigit((unsigned char)*p)&&number<=FORM_SPANS)number=number*10+(unsigned)(*p++-'0');
            if(p==line.z){if(number!=n+1||(n&&!body))return 0;n++;body=false;a=z<s.z?z+1:z;continue;}
        }
        if(n&&line.a<line.z)body=true;
        a=z<s.z?z+1:z;
    }
    return body?n:0;
}
static bool rule_test(const OutRule *r,Span s,size_t *actual,bool *supported){

    *supported=true;*actual=0;
    if(r->measure==OM_UNIT){
        FormIndex i={0};if(!index_build(s,&i))return false;
        size_t v[OUT_UNITS];bool words_ok,letters_ok,case_ok;metrics(s,&i,v,&words_ok,&letters_ok,&case_ok);
        *actual=v[r->unit];*supported=!i.limited&&metric_valid(r->unit,words_ok,letters_ok,case_ok);index_free(&i);
    }else if(r->measure==OM_PREFIX)*actual=starts(s,r->literal);
    else if(r->measure==OM_SUFFIX)*actual=ends(s,r->literal);
    else if(r->measure==OM_SECTION)*actual=section_count(s,r->literal);
    else if(r->measure==OM_PARA_DIVIDER){
        FormIndex i={0};if(!index_build(s,&i))return false;
        const Spans *p=&i.scope[OS_PARAGRAPH];Span full=trim(s);
        bool ok=p->n&&i.dividers==p->n-1&&full.a==p->v[0].a&&full.z==p->v[p->n-1].z;
        for(size_t j=1;j<p->n&&ok;j++){
            Span gap=trim((Span){p->v[j-1].z,p->v[j].a});
            ok=gap.z-gap.a==(ptrdiff_t)strlen(r->literal)&&starts(gap,r->literal);
        }
        *actual=ok;*supported=!i.limited;index_free(&i);
    }
    else if(r->measure==OM_POSTSCRIPT||r->measure==OM_PARA_START){
        FormIndex i={0};if(!index_build(s,&i))return false;
        const Spans *p=&i.scope[OS_PARAGRAPH];*supported=!i.limited;
        if(r->measure==OM_PARA_START){if(r->unit>0&&(size_t)r->unit<=p->n)*actual=paragraph_first(p->v[r->unit-1],r->literal);}
        else if(p->n>=2){
            Span last=p->v[p->n-1];size_t n=strlen(r->literal);
            *actual=starts(last,r->literal)&&last.z-last.a>(ptrdiff_t)n&&isspace((unsigned char)last.a[n])&&trim((Span){last.a+n,last.z}).a<last.z;
        }
        index_free(&i);
    }
    else{
        bool word=r->measure==OM_WORD;
        if(word){
            const char *literal=r->literal,*end=literal+strlen(literal);
            for(const char *p=literal;p<end;){uint32_t cp=chat_uc_next(&p,end);if(chat_uc_needs_word_segmentation(cp))*supported=false;}
            char *folded=chat_uc_map(s.a,(size_t)(s.z-s.a),UC_TO_FOLD),*needle=chat_uc_map(literal,strlen(literal),UC_TO_FOLD);
            if(!folded||!needle){free(folded);free(needle);return false;}
            *actual=occurrence((Span){folded,folded+strlen(folded)},needle,true);free(folded);free(needle);
        }else *actual=occurrence(s,r->literal,false);
    }
    return true;
}
bool contract_measure_literal(const OutRule *r,const char *content,size_t *count,bool *supported){
    *count=0;*supported=false;
    if(r->scope!=OS_ALL||!r->literal||!*r->literal||
       (r->measure!=OM_WORD&&r->measure!=OM_TEXT&&r->measure!=OM_CHAR))return true;
    /* A nonempty ASCII whitespace separator cannot be part of a match
       when the literal contains no ASCII whitespace. Word boundaries
       also survive the separator; use the same Unicode predicate as QC. */
    for(const unsigned char *p=(const unsigned char*)r->literal;*p;p++)
        if(isspace(*p))return true;
    return rule_test(r,(Span){content,content+strlen(content)},count,supported);
}
static bool number_sequence(const FormIndex *i){
    size_t n=0;
    for(size_t j=0;j<i->scope[OS_LINE].n;j++){
        Span s=i->scope[OS_LINE].v[j];const char *body=NULL;if(item_kind(s,&body)!=2)continue;
        unsigned long value=0;for(const char *p=s.a;p<body&&isdigit((unsigned char)*p);p++){if(value>FORM_SPANS)return false;value=value*10+(unsigned)(*p-'0');}
        if(value!=++n)return false;
    }
    return n>0;
}
static bool json_answer(Span s){
    const char *prefix="{\"answer\":\"";if(!starts(s,prefix))return false;
    const char *p=s.a+strlen(prefix);
    while(p<s.z){
        unsigned char ch=(unsigned char)*p++;
        if(ch=='"')return s.z-p==1&&*p=='}';
        if(ch<32)return false;
        if(ch=='\\'){
            if(p==s.z)return false;
            ch=(unsigned char)*p++;
            if(ch=='u'){if(s.z-p<4)return false;for(size_t k=0;k<4;k++)if(!isxdigit((unsigned char)*p++))return false;}
            else if(!strchr("\"\\/bfnrt",ch))return false;
        }
    }return false;
}
bool contract_measure(const char *content,size_t counts[OUT_UNITS],bool *word_supported){
    Span full={content,content+strlen(content)};FormIndex i={0};
    if(!index_build(full,&i))return false;
    bool letters,cs;metrics(full,&i,counts,word_supported,&letters,&cs);
    bool ok=!i.limited;index_free(&i);return ok;
}
bool contract_verify(const OutContract *c,const char *s,bool *satisfied,char **observation){
    *satisfied=false;*observation=NULL;Span full={s,s+strlen(s)};FormIndex index={0};
    if(!index_build(full,&index))return false;
    size_t v[OUT_UNITS];bool words_ok,letters_ok,case_ok;metrics(full,&index,v,&words_ok,&letters_ok,&case_ok);
    bool ok=!c->contradictory&&!c->unparsed_constraint&&!index.limited;ChatBuf b={0};
    for(int j=0;j<OUT_UNITS;j++)if(c->range[j].active){
        bool pass=in_range(&c->range[j],v[j])&&metric_valid(j,words_ok,letters_ok,case_ok);ok&=pass;
        /* Use the same interval notation as the public contract description.
           Diagnostic punctuation must not independently violate a requested
           comma-free response; the endpoints remain explicit. */
        cb_fmt(&b,"%s%s=%zu required [%zu..",b.n?"; ":"",names[j],v[j],c->range[j].min);
        if(c->range[j].max==SIZE_MAX)cb_add(&b,"unbounded]");else cb_fmt(&b,"%zu]",c->range[j].max);
        if(!metric_valid(j,words_ok,letters_ok,case_ok))cb_add(&b," (token classification unsupported)");
    }
    for(size_t j=0;j<c->rule_count;j++){
        const OutRule *r=&c->rules[j];const Spans *units=&index.scope[r->scope];bool pass=units->n>0;size_t failed=0,a=0;bool supported=true;
        for(size_t k=0;k<units->n;k++){
            bool valid=true;if(!rule_test(r,units->v[k],&a,&valid)){index_free(&index);free(b.s);return false;}
            supported&=valid;if(!valid||!in_range(&r->range,a)){failed++;pass=false;}
        }
        ok&=pass;cb_fmt(&b,"%s%s %s",b.n?"; ":"",scopes[r->scope],r->measure==OM_UNIT?names[r->unit]:matches[r->measure]);
        if(r->literal)cb_fmt(&b," \"%s\"",r->literal);
        cb_fmt(&b,": %zu/%zu units satisfy [%zu..",units->n-failed,units->n,r->range.min);
        if(r->range.max==SIZE_MAX)cb_add(&b,"unbounded]");else cb_fmt(&b,"%zu]",r->range.max);
        if(r->scope==OS_ALL)cb_fmt(&b," (actual %zu)",a);
        if(!supported)cb_add(&b," (unsupported token classification)");
    }
#define FLAG(label,pass_expr) do{bool flag_pass=(pass_expr);ok&=flag_pass;cb_fmt(&b,"%s%s=%s",b.n?"; ":"",label,flag_pass?"yes":"no");}while(0)
    if(c->bullets)FLAG("bullets",v[OUT_BULLETS]>0);
    if(c->numbered)FLAG("numbered-list",number_sequence(&index));
    if(c->no_comma)FLAG("comma-free",!has_comma(s));
    if(c->quoted)FLAG("quoted",full.z-full.a>=2&&starts(full,"\"")&&ends(full,"\""));
    if(c->json)FLAG("json",json_answer(full));
    Span inner=full;
    if(c->quoted&&starts(full,"\"")&&ends(full,"\"")&&full.z-full.a>=2){inner.a++;inner.z--;}
    if(c->prefix)FLAG("prefix",starts(inner,c->prefix));
    if(c->suffix)FLAG("suffix",ends(inner,c->suffix));
    if(c->uppercase||c->lowercase){
        bool pass=true,seen=false;
        for(const char *p=full.a;p<full.z;){
            unsigned f=chat_uc_flags(chat_uc_next(&p,full.z));seen|=(f&(UC_UPPER|UC_LOWER|UC_TITLE))!=0;
            if((c->uppercase&&(f&(UC_LOWER|UC_TITLE)))||(c->lowercase&&(f&(UC_UPPER|UC_TITLE))))pass=false;
        }
        FLAG("unicode-case",pass&&seen);
    }
#undef FLAG
    if(c->contradictory)cb_add(&b,"; contradictory constraints");
    if(c->unparsed_constraint)cb_add(&b,"; additional instruction remains unparsed");
    if(index.limited)cb_add(&b,"; measurement scope limit exceeded");
    index_free(&index);*observation=cb_take(&b);if(!*observation)return false;*satisfied=ok;return true;
}
static char *json(const char *s){
    ChatBuf b={0};cb_add(&b,"{\"answer\":\"");for(const unsigned char *p=(const unsigned char*)s;*p;p++){
        if(*p=='"'||*p=='\\'){char z='\\';cb_addn(&b,&z,1);cb_addn(&b,(const char*)p,1);}
        else if(*p=='\n')cb_add(&b,"\\n");else if(*p=='\r')cb_add(&b,"\\r");else if(*p=='\t')cb_add(&b,"\\t");
        else if(*p<32)cb_fmt(&b,"\\u%04x",(unsigned)*p);else cb_addn(&b,(const char*)p,1);
    }cb_add(&b,"\"}");return cb_take(&b);
}
static bool protected_surface(const char *s){return chat_contains(s,"://")||strchr(s,'`')||chat_contains(s,"|")||chat_contains(s,"\n#");}
static char *case_surface(const OutContract *c,const char *s){
    if(!protected_surface(s)&&(c->uppercase||c->lowercase))return chat_uc_map(s,strlen(s),c->uppercase?UC_TO_UPPER:UC_TO_LOWER);
    return chat_dup(s);
}
/* The lexical presentation layer has the same input and result contract as
 * the ordinary renderer. Every change is confined to an explicitly requested
 * surface axis. Source words, quoted material and literal operands remain
 * protected. The final verifier, not the construction heuristic, certifies it. */
#define FORM_CASE_WORDS 2048
#define FORM_REPAIR_BYTES 32768u
typedef struct {Span span;unsigned char category,chosen;bool neutral,locked;} CaseWord;
enum {CASE_MIXED,CASE_UPPER,CASE_LOWER};
static bool overlap(Span a,Span b){return a.a<b.z&&b.a<a.z;}
static bool literal_overlaps(Span whole,Span part,const char *literal){
    if(!literal||!*literal)return false;
    size_t n=strlen(literal);
    if(n>(size_t)(whole.z-whole.a))return false;
    size_t offset=(size_t)(part.a-whole.a);
    const char *first=offset>=n-1?part.a-(n-1):whole.a;
    for(const char *p=first;p<part.z&&(size_t)(whole.z-p)>=n;p++){
        if(!memcmp(p,literal,n)&&overlap(part,(Span){p,p+n}))return true;
    }
    return false;
}
static bool literal_protected(const OutContract *c,Span whole,Span part){
    if(literal_overlaps(whole,part,c->prefix)||literal_overlaps(whole,part,c->suffix))return true;
    for(size_t j=0;j<c->rule_count;j++){
        const OutRule *r=&c->rules[j];
        if(r->literal&&r->measure!=OM_WORD&&r->measure!=OM_CHAR&&literal_overlaps(whole,part,r->literal))return true;
    }
    /* Do not alter embedded quoted text even when later punctuation or case
       presentation is requested. Apostrophes within words are not quotes. */
    const char *opening=NULL;uint32_t closing=0;
    for(const char *p=whole.a;p<whole.z;){
        const char *q=p;uint32_t ch=chat_uc_next(&q,whole.z);
        if(opening&&ch==closing){
            if(overlap(part,(Span){opening,q}))return true;
            opening=NULL;closing=0;
        }else if(!opening&&(ch=='"'||ch==0x201c||ch==0xab||ch==0x300c||ch==0x300e)){
            opening=p;
            closing=ch=='"'?'"':ch==0x201c?0x201d:ch==0xab?0xbb:ch==0x300c?0x300d:0x300f;
        }
        if(p>=part.z&&!opening)break;
        p=q;
    }
    return opening&&overlap(part,(Span){opening,whole.z});
}
static unsigned char case_category(Span word,size_t *cased){
    bool u=false,l=false,t=false;*cased=0;
    for(const char *p=word.a;p<word.z;){
        unsigned f=chat_uc_flags(chat_uc_next(&p,word.z));
        u|=(f&UC_UPPER)!=0;l|=(f&UC_LOWER)!=0;t|=(f&UC_TITLE)!=0;
        *cased+=(f&(UC_UPPER|UC_LOWER|UC_TITLE))!=0;
    }
    return u&&!l&&!t?CASE_UPPER:l&&!u&&!t?CASE_LOWER:CASE_MIXED;
}
static char *mixed_word(Span word){
    ChatBuf b={0};bool first=true;
    for(const char *p=word.a;p<word.z;){
        const char *q=p;unsigned f=chat_uc_flags(chat_uc_next(&q,word.z));
        bool cased=(f&(UC_UPPER|UC_LOWER|UC_TITLE))!=0;
        if(cased){
            char *v=chat_uc_map(p,(size_t)(q-p),first?UC_TO_UPPER:UC_TO_LOWER);
            if(!v){free(b.s);return NULL;}
            bool ok=cb_add(&b,v);free(v);if(!ok){free(b.s);return NULL;}
            first=false;
        }else if(!cb_addn(&b,p,(size_t)(q-p))){free(b.s);return NULL;}
        p=q;
    }
    return cb_take(&b);
}
static size_t range_distance(size_t a,size_t b){return a>b?a-b:b-a;}
static size_t between(size_t n,size_t a,size_t z){return n<a?a:n>z?z:n;}
static bool case_targets(const OutContract *c,size_t total,size_t neutral,const size_t old[3],const size_t fixed[3],size_t goal[3]){
    const OutRange *u=&c->range[OUT_UPPER_WORDS],*l=&c->range[OUT_LOWER_WORDS];
    if((u->active&&u->max<fixed[CASE_UPPER])||(l->active&&l->max<fixed[CASE_LOWER]))return false;
    size_t umin=u->active&&u->min>fixed[CASE_UPPER]?u->min-fixed[CASE_UPPER]:0;
    size_t lmin=l->active&&l->min>fixed[CASE_LOWER]?l->min-fixed[CASE_LOWER]:0;
    size_t umax=u->active&&u->max-fixed[CASE_UPPER]<total?u->max-fixed[CASE_UPPER]:total;
    size_t lmax=l->active&&l->max-fixed[CASE_LOWER]<total?l->max-fixed[CASE_LOWER]:total;
    if(umin>umax||lmin>lmax)return false;
    size_t score=SIZE_MAX;
    for(size_t a=umin;a<=umax;a++){
        if(a>total||total-a<lmin)continue;
        size_t lo=lmin,hi=lmax<total-a?lmax:total-a;
        if(total-a>neutral&&lo<total-a-neutral)lo=total-a-neutral;
        if(lo>hi)continue;
        size_t b=between(old[CASE_LOWER],lo,hi),m=total-a-b;
        size_t cost=range_distance(a,old[CASE_UPPER])+range_distance(b,old[CASE_LOWER])+range_distance(m,old[CASE_MIXED]);
        if(cost<score){score=cost;goal[CASE_UPPER]=a;goal[CASE_LOWER]=b;goal[CASE_MIXED]=m;}
    }
    return score!=SIZE_MAX;
}
static char *case_cardinality_surface(const OutContract *c,const char *s){
    if(strlen(s)>FORM_REPAIR_BYTES||c->uppercase||c->lowercase||protected_surface(s)||
       (!c->range[OUT_UPPER_WORDS].active&&!c->range[OUT_LOWER_WORDS].active))return chat_dup(s);
    CaseWord *words=calloc(FORM_CASE_WORDS,sizeof(*words));if(!words)return NULL;
    Span full={s,s+strlen(s)};size_t n=0,total=0,neutral=0,old[3]={0},fixed[3]={0};
    for(const char *p=full.a;p<full.z;){
        const char *q=p;uint32_t cp=chat_uc_next(&q,full.z);unsigned f=chat_uc_flags(cp);
        if(!(f&(UC_LETTER|UC_NUMBER))&&cp!='_'){p=q;continue;}
        const char *z=q;
        while(z<full.z){
            const char *r=z;uint32_t w=chat_uc_next(&r,full.z);
            if(!word_cp(w))break;
            z=r;
        }
        if(n==FORM_CASE_WORDS){free(words);return chat_dup(s);}
        Span span={p,z};size_t cased=0;unsigned char kind=case_category(span,&cased);
        bool frozen=!cased||literal_protected(c,full,span);
        bool can_neutral=kind==CASE_MIXED||cased>=2;
        words[n++]=(CaseWord){span,kind,255,can_neutral,frozen};p=z;
        if(frozen){if(cased)fixed[kind]++;}else{total++;old[kind]++;neutral+=can_neutral;}
    }
    size_t goals[3]={0};
    if(total<2){free(words);return chat_dup(s);}
    if(!case_targets(c,total,neutral,old,fixed,goals)){free(words);return chat_dup(s);}
    size_t remaining[3]={goals[0],goals[1],goals[2]};
    /* Keep original mixed-case words before selecting other convertible
       words; then keep existing uppercase/lowercase words wherever possible. */
    for(size_t j=0;j<n&&remaining[CASE_MIXED];j++)
        if(!words[j].locked&&words[j].category==CASE_MIXED){words[j].chosen=CASE_MIXED;remaining[CASE_MIXED]--;}
    for(size_t pass=0;pass<2&&remaining[CASE_MIXED];pass++)for(size_t j=0;j<n&&remaining[CASE_MIXED];j++){
        CaseWord *w=words+j;if(w->locked||w->chosen!=255||!w->neutral)continue;
        if(!pass&&old[w->category]<=goals[w->category])continue;
        w->chosen=CASE_MIXED;remaining[CASE_MIXED]--;
    }
    for(size_t j=0;j<n;j++){
        CaseWord *w=words+j;
        if(!w->locked&&w->chosen==255&&remaining[w->category]){
            w->chosen=w->category;remaining[w->category]--;
        }
    }
    for(size_t j=0;j<n;j++)if(!words[j].locked&&words[j].chosen==255){
        unsigned char kind=remaining[CASE_UPPER]?CASE_UPPER:remaining[CASE_LOWER]?CASE_LOWER:CASE_MIXED;
        if(!remaining[kind]||(kind==CASE_MIXED&&!words[j].neutral)){free(words);return chat_dup(s);}
        words[j].chosen=kind;remaining[kind]--;
    }
    if(remaining[0]||remaining[1]||remaining[2]){free(words);return chat_dup(s);}
    ChatBuf b={0};const char *a=full.a;bool ok=true;
    for(size_t j=0;j<n&&ok;j++){
        CaseWord *w=words+j;if(w->locked||w->chosen==w->category)continue;
        char *v=w->chosen==CASE_MIXED?mixed_word(w->span):chat_uc_map(w->span.a,(size_t)(w->span.z-w->span.a),w->chosen==CASE_UPPER?UC_TO_UPPER:UC_TO_LOWER);
        size_t cased=0;
        if(!v){ok=false;break;}
        bool valid=case_category((Span){v,v+strlen(v)},&cased)==w->chosen&&cased;
        if(!valid){free(v);free(b.s);free(words);return chat_dup(s);}
        ok=cb_addn(&b,a,(size_t)(w->span.a-a))&&cb_add(&b,v);free(v);a=w->span.z;
    }
    ok=ok&&cb_add(&b,a);free(words);
    return ok?cb_take(&b):(free(b.s),(char*)NULL);
}
static bool plain_grouped_thousands(const OutContract *c,Span full,const char *a,const char *z){
    if(!c->english||a==full.a||z==full.z||!isdigit((unsigned char)a[-1])||!isdigit((unsigned char)*z))return false;
    const char *p=z;size_t count=0;while(p<full.z&&isdigit((unsigned char)*p)){p++;count++;}
    return count==3;
}
static char *comma_surface(const OutContract *c,const char *s){
    if(!c->no_comma||strlen(s)>FORM_REPAIR_BYTES||protected_surface(s))return chat_dup(s);
    Span full={s,s+strlen(s)};ChatBuf b={0};bool ok=true;
    for(const char *p=full.a;p<full.z&&ok;){
        const char *q=p;uint32_t cp=chat_uc_next(&q,full.z);
        if(comma_cp(cp)&&!literal_protected(c,full,(Span){p,q})){
            bool numeric=p>full.a&&q<full.z&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)*q);
            if(cp==','&&plain_grouped_thousands(c,full,p,q)){p=q;continue;}
            /* A comma between digits can be decimal notation. Do not
               reinterpret an ambiguous value merely to remove punctuation. */
            if(!numeric){ok=cb_add(&b,cp==0x3001||cp==0xff0c?"；":cp==0x060c?"؛":";");p=q;continue;}
        }
        ok=cb_addn(&b,p,(size_t)(q-p));p=q;
    }
    return ok?cb_take(&b):(free(b.s),(char*)NULL);
}
/* Alphabetic scripts with interword separation must not concatenate
 * adjacent boundary and content words. The English selector alone does
 * not identify Cyrillic or Devanagari text. */
static bool boundary_spaced(const char*s){
    const char*z=s+strlen(s);
    while(s<z){uint32_t cp=chat_uc_next(&s,z);
        if((cp>=0x0370&&cp<=0x052f)||(cp>=0x0900&&cp<=0x0dff))return true;
    }
    return false;
}
static char *boundaries(const OutContract *c,const char *s){
    ChatBuf b={0};Span a={s,s+strlen(s)};
    if(c->prefix&&!starts(a,c->prefix))cb_fmt(&b,"%s%s",c->prefix,(c->english||(boundary_spaced(s)&&boundary_spaced(c->prefix)))?" ":"");
    cb_add(&b,s);if(c->suffix&&!ends(a,c->suffix))cb_fmt(&b,"%s%s",(c->english||(boundary_spaced(s)&&boundary_spaced(c->suffix)))?" ":"",c->suffix);
    char *v=cb_take(&b);if(!v)return NULL;
    if(c->quoted){Span t={v,v+strlen(v)};if(!starts(t,"\"")||!ends(t,"\"")){cb_fmt(&b,"\"%s\"",v);free(v);v=cb_take(&b);if(!v)return NULL;}}
    if(c->json){char *z=json(v);free(v);v=z;}return v;
}
/* Explicitly requested literal boundary operators carry their own
 * content authorization. Apply only to the actual scoped text units;
 * never infer/prepend additional filler or edit unrelated material. */
static bool scope_literals(const OutContract *c,OutScope scope,const char **prefix,const char **suffix,bool *compatible){
    *prefix=*suffix=NULL;*compatible=true;
    for(size_t j=0;j<c->rule_count;j++){
        const OutRule *r=&c->rules[j];if(r->scope!=scope||(r->measure!=OM_PREFIX&&r->measure!=OM_SUFFIX)||r->range.min!=1)continue;
        const char **slot=r->measure==OM_PREFIX?prefix:suffix;
        if(!*slot){*slot=r->literal;continue;}
        const char *shorter=*slot,*longer=r->literal;if(strlen(shorter)>strlen(longer)){const char *swap=shorter;shorter=longer;longer=swap;}
        Span v={longer,longer+strlen(longer)};
        if((r->measure==OM_PREFIX&&!starts(v,shorter))||(r->measure==OM_SUFFIX&&!ends(v,shorter))){*compatible=false;return true;}
        *slot=longer;
    }return true;
}
static char *scoped_boundaries(const OutContract *c,const char *s){
    char *v=chat_dup(s);if(!v)return NULL;if(protected_surface(s))return v;
    const OutScope order[]={OS_SENTENCE,OS_ITEM,OS_LINE,OS_PARAGRAPH};
    for(size_t j=0;j<sizeof(order)/sizeof(*order);j++){
        const char *prefix=NULL,*suffix=NULL;bool compatible=false;
        scope_literals(c,order[j],&prefix,&suffix,&compatible);
        if(!compatible||(!prefix&&!suffix))continue;
        FormIndex i={0};Span full={v,v+strlen(v)};
        if(!index_build(full,&i)){free(v);return NULL;}
        if(i.limited){index_free(&i);continue;}
        Spans *spans=&i.scope[order[j]];ChatBuf b={0};const char *a=v;
        for(size_t k=0;k<spans->n;k++){
            Span part=spans->v[k];cb_addn(&b,a,(size_t)(part.a-a));
            if(prefix&&!starts(part,prefix))cb_fmt(&b,"%s%s",prefix,c->english?" ":"");
            cb_addn(&b,part.a,(size_t)(part.z-part.a));
            if(suffix&&!ends(part,suffix))cb_fmt(&b,"%s%s",c->english?" ":"",suffix);
            a=part.z;
        }
        cb_add(&b,a);index_free(&i);free(v);v=cb_take(&b);if(!v)return NULL;
    }return v;
}
/* Choose complete contiguous spans, not a truncation. The per-group
 * predicates prune partitions before final measurement of the whole form. */
typedef enum { L_PARAGRAPH,L_LINE,L_BULLET,L_NUMBERED } Layout;
static OutScope group_scope(Layout layout){return layout==L_PARAGRAPH?OS_PARAGRAPH:layout==L_LINE?OS_LINE:OS_ITEM;}
static char *join_atoms(const Spans *atoms,size_t a,size_t z,bool en){
    ChatBuf b={0};for(size_t j=a;j<z;j++){
        if(j>a&&(en||atoms->v[j-1].z<atoms->v[j].a))cb_add(&b," ");
        cb_addn(&b,atoms->v[j].a,(size_t)(atoms->v[j].z-atoms->v[j].a));
    }return cb_take(&b);
}
static bool group_allowed(const OutContract *c,const Spans *atoms,size_t a,size_t z,Layout layout,bool en,bool *pass){
    *pass=true;OutScope scope=group_scope(layout);bool any=false;
    for(size_t j=0;j<c->rule_count;j++)if(c->rules[j].scope==scope)any=true;
    if(!any)return true;
    char *text=join_atoms(atoms,a,z,en);if(!text)return false;
    const char *prefix=NULL,*suffix=NULL;bool compatible=false;
    scope_literals(c,scope,&prefix,&suffix,&compatible);
    if(!compatible){free(text);*pass=false;return true;}
    if(prefix||suffix){
        Span plain={text,text+strlen(text)};ChatBuf b={0};bool ok=true;
        if(prefix&&!starts(plain,prefix))ok=cb_fmt(&b,"%s%s",prefix,en?" ":"");
        ok=ok&&cb_add(&b,text);
        if(suffix&&!ends(plain,suffix))ok=ok&&cb_fmt(&b,"%s%s",en?" ":"",suffix);
        free(text);text=ok?cb_take(&b):NULL;if(!text){free(b.s);return false;}
    }
    Span span={text,text+strlen(text)};
    for(size_t j=0;j<c->rule_count&&*pass;j++){
        const OutRule *r=&c->rules[j];if(r->scope!=scope||r->measure>=OM_PREFIX)continue;
        size_t actual=0;bool supported=true;
        if(!rule_test(r,span,&actual,&supported)){free(text);return false;}
        *pass=supported&&in_range(&r->range,actual);
    }
    free(text);return true;
}
/* Dynamic programming finds a partition of fixed ordered semantic units.
 * The deterministic predecessor choice prefers balanced groups when
 * several valid partitions exist; all candidates are verified afterward. */
static bool partition(const OutContract *c,const Spans *atoms,size_t groups,Layout layout,bool en,size_t cut[FORM_GROUPS+1],size_t *budget,bool *found,unsigned variant){
    *found=false;int prev[FORM_GROUPS+1][FORM_ATOMS+1];
    for(size_t k=0;k<=groups;k++)for(size_t j=0;j<=atoms->n;j++)prev[k][j]=-1;
    prev[0][0]=0;
    for(size_t k=1;k<=groups;k++)for(size_t z=k;z<=atoms->n-(groups-k);z++){
        size_t center=variant==1?k-1:variant==2?z-1:(k-1)*atoms->n/groups;
        for(size_t off=0;off<=atoms->n;off++){
            size_t cand[2]={center>=off?center-off:SIZE_MAX,center+off};
            for(size_t t=0;t<(off?2u:1u);t++){
                size_t a=cand[t];if(a<k-1||a>=z||prev[k-1][a]<0)continue;
                if(!*budget)return true;
                (*budget)--;
                bool pass=false;if(!group_allowed(c,atoms,a,z,layout,en,&pass))return false;
                if(pass){prev[k][z]=(int)a;break;}
            }
            if(prev[k][z]>=0)break;
        }
    }
    if(prev[groups][atoms->n]<0)return true;
    size_t z=atoms->n;cut[groups]=z;for(size_t k=groups;k>0;k--){z=(size_t)prev[k][z];cut[k-1]=z;}
    *found=true;return true;
}
static char *layout_text(const Spans *atoms,const size_t *cut,size_t groups,Layout layout,size_t paragraphs,bool en){
    ChatBuf b={0};size_t p=1;
    for(size_t j=0;j<groups;j++){
        if(j){if(layout==L_PARAGRAPH)cb_add(&b,"\n\n");else{
            size_t before=j*paragraphs/groups;
            cb_add(&b,before>=p?"\n\n":"\n");if(before>=p)p++;
        }}
        if(layout==L_BULLET)cb_add(&b,"- ");else if(layout==L_NUMBERED)cb_fmt(&b,"%zu. ",j+1);
        char *part=join_atoms(atoms,cut[j],cut[j+1],en);if(!part){free(b.s);return NULL;}cb_add(&b,part);free(part);
    }
    return cb_take(&b);
}
/* Refine only explicit textual separation. Semicolons are complete
 * independent clauses; a colon introducing a list licenses comma-separated
 * units; numeric punctuation, abbreviations and quoted/nested operands do
 * not establish a split. Every non-layout byte remains in an ordered span. */
static bool split_explicit_atoms(Span sentence,Spans *out,bool *limited){
    size_t commas=0;bool colon=false;unsigned nested=0;uint32_t quote=0;
    for(const char *p=sentence.a;p<sentence.z;){
        const char *q=p;uint32_t cp=chat_uc_next(&q,sentence.z);
        if(quote){if(cp==quote)quote=0;}
        else if(cp=='"'||cp==0x201c||cp==0x300c||cp==0x300e||cp==0xab){quote=cp=='"'?'"':cp==0x201c?0x201d:cp==0x300c?0x300d:cp==0x300e?0x300f:0xbb;}
        else if(cp=='('||cp=='['||cp=='{'||cp==0xff08)nested++;
        else if(cp==')'||cp==']'||cp=='}'||cp==0xff09){if(nested)nested--;}
        else if(!nested){
            if(cp==':'||cp==0xff1a)colon=true;
            if((cp==','||cp==0x3001||cp==0xff0c)&&colon&&!(p>sentence.a&&q<sentence.z&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)*q)))commas++;
        }
        p=q;
    }
    const char *a=sentence.a;colon=false;nested=0;quote=0;
    for(const char *p=sentence.a;p<sentence.z;){
        const char *q=p;uint32_t cp=chat_uc_next(&q,sentence.z);bool split=false;
        if(quote){if(cp==quote)quote=0;}
        else if(cp=='"'||cp==0x201c||cp==0x300c||cp==0x300e||cp==0xab){quote=cp=='"'?'"':cp==0x201c?0x201d:cp==0x300c?0x300d:cp==0x300e?0x300f:0xbb;}
        else if(cp=='('||cp=='['||cp=='{'||cp==0xff08)nested++;
        else if(cp==')'||cp==']'||cp=='}'||cp==0xff09){if(nested)nested--;}
        else if(!nested){
            if(cp==':'||cp==0xff1a)colon=true;
            if(cp==';'||cp==0xff1b)split=true;
            if((cp==','||cp==0x3001||cp==0xff0c)&&colon&&commas>=2&&!(p>sentence.a&&q<sentence.z&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)*q)))split=true;
        }
        if(split&&trim((Span){a,p}).a<trim((Span){a,p}).z&&trim((Span){q,sentence.z}).a<sentence.z){
            if(!push(out,(Span){a,q},limited))return false;
            a=q;
        }
        p=q;
    }
    return push(out,(Span){a,sentence.z},limited);
}
static bool refine_atoms(const Spans *base,Spans *out,bool *limited){
    for(size_t j=0;j<base->n;j++)if(!split_explicit_atoms(base->v[j],out,limited))return false;
    return true;
}
/* A line break is a presentation separator, not a new paragraph or an
 * independent statement. Explicit line-length/layout contracts may wrap
 * preserved whitespace-delimited units without inventing semantic atoms. */
static bool wrapping_atoms(const Spans *base,Spans *out,bool *limited){
    for(size_t j=0;j<base->n;j++){
        Span span=base->v[j];const char *a=span.a;bool in=false;
        for(const char *p=span.a;p<span.z;){
            const char *q=p;uint32_t cp=chat_uc_next(&q,span.z);bool space=(chat_uc_flags(cp)&UC_SPACE)!=0;
            if(!space&&!in){a=p;in=true;}
            else if(space&&in){if(!push(out,(Span){a,p},limited))return false;in=false;}
            p=q;
        }
        if(in&&!push(out,(Span){a,span.z},limited))return false;
    }
    return true;
}
typedef struct {const char *marker;size_t min,max;bool active,compatible;} SectionLayout;
static SectionLayout section_layout(const OutContract *c){
    SectionLayout sec={.max=FORM_GROUPS,.compatible=true};
    for(size_t j=0;j<c->rule_count;j++){
        const OutRule *r=&c->rules[j];if(r->scope!=OS_ALL||r->measure!=OM_SECTION)continue;
        if(!r->literal||!*r->literal||(sec.marker&&strcmp(sec.marker,r->literal))){sec.compatible=false;continue;}
        sec.active=true;sec.marker=r->literal;
        if(r->range.min>sec.min)sec.min=r->range.min;
        if(r->range.max<sec.max)sec.max=r->range.max;
    }
    sec.compatible=sec.compatible&&sec.min<=sec.max;
    return sec;
}
static char *hierarchical_layout_text(const Spans *atoms,const size_t *cut,size_t n,Layout layout,size_t paragraphs,size_t sections,const char *marker,bool en){
    ChatBuf b={0};size_t previous_section=0,previous_paragraph=0;bool ok=true;
    for(size_t j=0;j<n&&ok;j++){
        size_t sec=sections?j*sections/n+1:0,para=j*paragraphs/n+1;
        bool header=sec&&sec!=previous_section;
        if(j)ok=cb_add(&b,para!=previous_paragraph||layout==L_PARAGRAPH?"\n\n":"\n");
        if(ok&&header)ok=cb_fmt(&b,"%s %zu\n",marker,sec);
        if(ok&&layout==L_BULLET)ok=cb_add(&b,"- ");
        else if(ok&&layout==L_NUMBERED)ok=cb_fmt(&b,"%zu. ",j+1);
        char *part=ok?join_atoms(atoms,cut[j],cut[j+1],en):NULL;
        if(!part){free(b.s);return NULL;}
        ok=cb_add(&b,part);free(part);previous_section=sec;previous_paragraph=para;
    }
    return ok?cb_take(&b):(free(b.s),(char*)NULL);
}
/* Realize title and emphasis as surface operators on the adopted
 * content. The heading is derived from actual content; highlighting
 * wraps nonempty existing spans, never invents or repeats content. */
static char *rich_surface(const OutContract *c,const char *surface){
    Span full={surface,surface+strlen(surface)};ChatBuf b={0};
    if(c->range[OUT_TITLES].active&&c->range[OUT_TITLES].min&&marked_spans(full,"<<",">>")==0){
        const char *a=trim(full).a,*z=a;size_t words=0;bool in=false;
        const char *definition=!strncmp(a,"The term ",9)?strstr(a+9," refers to "):NULL;
        if(definition&&definition-(a+9)<90){a+=9;z=definition;}else{
        while(z<full.z&&z-a<110){
            const char *next=z;uint32_t cp=chat_uc_next(&next,full.z);
            if(cp=='\n'||cp=='!'||cp=='?'||cp=='.'||cp=='<'||cp=='>'||cp=='*'||cp==':'||cp==0x3002)break;
            bool word=(chat_uc_flags(cp)&(UC_LETTER|UC_NUMBER|UC_MARK))!=0;
            if(word&&!in&&++words>6)break;
            in=word;z=next;
        }
        }
        Span title=trim((Span){a,z});if(title.a<title.z)cb_fmt(&b,"<<%.*s>>\n",(int)(title.z-title.a),title.a);
    }
    size_t wanted=c->range[OUT_HIGHLIGHTS].active?c->range[OUT_HIGHLIGHTS].min:0;
    size_t existing=marked_spans(full,"*","*")+marked_spans(full,"**","**");
    if(wanted<=existing||protected_surface(surface)||strchr(surface,'*'))cb_add(&b,surface);
    else{
        size_t remain=wanted-existing;const char *p=surface;
        while(p<full.z){
            const char *next=p;uint32_t cp=chat_uc_next(&next,full.z);
            if(remain&&(chat_uc_flags(cp)&(UC_LETTER|UC_NUMBER))){
                const char *z=next;while(z<full.z){const char *r=z;uint32_t w=chat_uc_next(&r,full.z);if(!(chat_uc_flags(w)&(UC_LETTER|UC_NUMBER|UC_MARK)))break;z=r;}
                if(z-p>=3 && !((z-p==3&&(!memcmp(p,"the",3)||!memcmp(p,"The",3)))||(z-p==4&&(!memcmp(p,"term",4)||!memcmp(p,"Term",4))))){cb_add(&b,"*");cb_addn(&b,p,(size_t)(z-p));cb_add(&b,"*");remain--;p=z;continue;}
            }
            cb_addn(&b,p,(size_t)(next-p));p=next;
        }
    }
    return cb_take(&b);
}
/* Structural operations transform the adopted prose rather than
 * fabricate additional material. Only explicit headings/markers are
 * introduced. The final verifier measures the serialized result. */
static char *structural_surface(const OutContract *c,const char *surface){
    char *v=chat_dup(surface);if(!v||protected_surface(surface))return v;
    for(size_t j=0;j<c->rule_count;j++){
        const OutRule *r=&c->rules[j];if(r->measure<OM_SECTION)continue;
        Span full={v,v+strlen(v)};size_t actual=0;bool supported=true;
        if(!rule_test(r,full,&actual,&supported)){free(v);return NULL;}
        if(supported&&in_range(&r->range,actual))continue;
        FormIndex i={0};if(!index_build(full,&i)){free(v);return NULL;}
        const Spans *sent=&i.scope[OS_SENTENCE],*para=&i.scope[OS_PARAGRAPH];ChatBuf b={0};bool ok=true,changed=false;
        if(!i.limited&&r->measure==OM_SECTION&&r->range.min&&r->range.min<=sent->n&&!actual&&!strstr(v,r->literal)){
            size_t n=r->range.min;changed=true;
            for(size_t k=0;k<n&&ok;k++){
                size_t a=k*sent->n/n,z=(k+1)*sent->n/n;
                char *part=join_atoms(sent,a,z,c->english);if(!part){ok=false;break;}
                ok=cb_fmt(&b,"%s%s %zu\n%s",k?"\n\n":"",r->literal,k+1,part);free(part);
            }
        }else if(!i.limited&&r->measure==OM_PARA_DIVIDER&&para->n>=2){
            changed=true;
            for(size_t k=0;k<para->n&&ok;k++){
                if(k)ok=cb_fmt(&b,"\n\n%s\n\n",r->literal);
                ok=ok&&cb_addn(&b,para->v[k].a,(size_t)(para->v[k].z-para->v[k].a));
            }
        }else if(!i.limited&&r->measure==OM_POSTSCRIPT&&sent->n>=2&&!strstr(v,r->literal)){
            Span last=sent->v[sent->n-1],before=trim((Span){full.a,last.a});changed=true;
            ok=cb_addn(&b,before.a,(size_t)(before.z-before.a))&&cb_fmt(&b,"\n\n%s %.*s",r->literal,(int)(last.z-last.a),last.a);
        }else if(!i.limited&&r->measure==OM_PARA_START&&r->unit>0&&(size_t)r->unit<=para->n){
            Span p=para->v[r->unit-1];changed=true;
            /* A requested first word is a complete whitespace-delimited
             * word. A colon attached to it is a heading token, not the
             * standalone operand. Use a separate typographical marker
             * and retain every original content byte. */
            ok=cb_addn(&b,full.a,(size_t)(p.a-full.a))&&cb_fmt(&b,"%s — ",r->literal)&&cb_add(&b,p.a);
        }
        index_free(&i);
        if(!ok){free(v);free(b.s);return NULL;}
        if(changed){free(v);v=cb_take(&b);if(!v)return NULL;}else free(b.s);
    }
    return v;
}
static bool offer_surface(const OutContract *c,char *v,char **best,char **obs,bool *fulfilled){
    char *proof=NULL;bool pass=false;
    if(!v)return false;
    if(!contract_verify(c,v,&pass,&proof)){free(v);return false;}
    if(pass||!*best){free(*best);free(*obs);*best=v;*obs=proof;*fulfilled=pass;}else{free(v);free(proof);}
    return true;
}
static bool attempt(const OutContract *c,const char *surface,char **best,char **obs,bool *fulfilled){
    char *scoped=scoped_boundaries(c,surface);if(!scoped)return false;
    char *structure=structural_surface(c,scoped);free(scoped);if(!structure)return false;
    char *rich=rich_surface(c,structure);free(structure);if(!rich)return false;
    char *v=boundaries(c,rich);if(!v){free(rich);return false;}
    bool envelope_refine=c->no_comma&&(c->json||c->quoted)&&!c->contradictory&&!c->unparsed_constraint;
    bool refine=!c->contradictory&&!c->unparsed_constraint&&!c->json&&!protected_surface(v)&&
        (c->no_comma||c->range[OUT_UPPER_WORDS].active||c->range[OUT_LOWER_WORDS].active);
    char *copy=refine?chat_dup(v):NULL;
    if(refine&&!copy){free(v);free(rich);return false;}
    bool ok=offer_surface(c,v,best,obs,fulfilled);
    if(ok&&!*fulfilled&&refine){
        char *clean=comma_surface(c,copy);
        if(!clean)ok=false;
        else{
            char *cased=case_cardinality_surface(c,clean);
            free(clean);
            if(!cased)ok=false;
            else if(strcmp(cased,copy))ok=offer_surface(c,cased,best,obs,fulfilled);
            else free(cased);
        }
    }
    if(ok&&!*fulfilled&&envelope_refine){
        char *clean=comma_surface(c,rich);
        if(!clean)ok=false;
        else if(strcmp(clean,rich))ok=offer_surface(c,boundaries(c,clean),best,obs,fulfilled);
        free(clean);
    }
    free(copy);free(rich);return ok;
}
/* A valid composite layout is a product of independent requested scopes,
 * not a sequence of destructive rewrites that may erase earlier markers.
 * Try section × paragraph × item/line groupings on complete source spans
 * and accept only the fully measured serialization. */
#define FORM_EXTENDED_BUDGET 20000u
#define FORM_EXTENDED_CANDIDATES 384u
static bool extended_layout(const OutContract *c,const Spans *atoms,bool refined,bool wrap,char **result,char **obs,bool *fulfilled){
    if(!atoms->n||atoms->n>FORM_ATOMS)return true;
    SectionLayout sec=section_layout(c);
    if(!sec.compatible)return true;
    const Layout choices[]={L_PARAGRAPH,L_LINE,L_BULLET,L_NUMBERED};
    size_t budget=FORM_EXTENDED_BUDGET,attempts=0;bool ok=true;
    for(size_t j=0;j<sizeof(choices)/sizeof(*choices)&&ok&&!*fulfilled&&budget&&attempts<FORM_EXTENDED_CANDIDATES;j++){
        Layout layout=choices[j];bool list=layout==L_BULLET||layout==L_NUMBERED;
        if(wrap&&layout!=L_LINE)continue;
        if(c->bullets&&layout!=L_BULLET)continue;
        if(c->numbered&&layout!=L_NUMBERED)continue;
        bool item_scope=false;for(size_t r=0;r<c->rule_count;r++)item_scope|=c->rules[r].scope==OS_ITEM;
        if(list&&!c->bullets&&!c->numbered&&!item_scope&&!c->range[OUT_ITEMS].active&&!c->range[OUT_BULLETS].active&&!c->range[OUT_NUMBERED].active)continue;
        size_t max=atoms->n<FORM_GROUPS?atoms->n:FORM_GROUPS;
        for(size_t n=1;n<=max&&ok&&!*fulfilled&&budget&&attempts<FORM_EXTENDED_CANDIDATES;n++){
            if(!in_range(&c->range[OUT_ITEMS],list?n:0)||!in_range(&c->range[OUT_BULLETS],layout==L_BULLET?n:0)||!in_range(&c->range[OUT_NUMBERED],layout==L_NUMBERED?n:0))continue;
            size_t smin=sec.active?sec.min:0,smax=sec.active&&sec.max<n?sec.max:sec.active?n:0;
            for(size_t sections=smin;sections<=smax&&ok&&!*fulfilled&&budget&&attempts<FORM_EXTENDED_CANDIDATES;sections++){
                if(!in_range(&c->range[OUT_LINES],n+sections))continue;
                size_t para_min=layout==L_PARAGRAPH?n:1,para_max=n;
                if(c->range[OUT_PARAGRAPHS].active){
                    if(para_min<c->range[OUT_PARAGRAPHS].min)para_min=c->range[OUT_PARAGRAPHS].min;
                    if(para_max>c->range[OUT_PARAGRAPHS].max)para_max=c->range[OUT_PARAGRAPHS].max;
                }
                if(para_min>para_max)continue;
                /* A section heading participates in paragraph measurements
                   at serialization time; ordinary group-only pruning would
                   incorrectly reject that still-valid candidate. */
                OutContract grouping=*c;
                if(sections&&layout==L_PARAGRAPH){
                    grouping.rule_count=0;
                    for(size_t r=0;r<c->rule_count;r++)if(c->rules[r].scope!=OS_PARAGRAPH)grouping.rules[grouping.rule_count++]=c->rules[r];
                }
                unsigned variants=sec.active||refined||wrap||c->rule_count?3u:1u;
                for(unsigned variant=0;variant<variants&&ok&&!*fulfilled&&budget&&attempts<FORM_EXTENDED_CANDIDATES;variant++){
                    size_t cut[FORM_GROUPS+1];bool found=false;
                    ok=partition(&grouping,atoms,n,layout,c->english,cut,&budget,&found,variant);
                    if(!ok||!found)continue;
                    for(size_t paragraphs=para_min;paragraphs<=para_max&&ok&&!*fulfilled&&attempts<FORM_EXTENDED_CANDIDATES;paragraphs++){
                        if(wrap&&paragraphs!=1)continue;
                        char *v=hierarchical_layout_text(atoms,cut,n,layout,paragraphs,sections,sec.marker,c->english);
                        if(!v)return false;
                        attempts++;ok=attempt(c,v,result,obs,fulfilled);free(v);
                    }
                }
            }
        }
    }
    return ok;
}
/* 構成の独立探索: meaning atoms remain in their original order. Unlike
 * the balanced-layout heuristic, independently enumerate boundaries of
 * lines/items, paragraphs and numbered sections. A candidate is adopted
 * only by the existing full serialized-surface verifier. */
#define FORM_COUPLED_NODES 60000u
#define FORM_COUPLED_LEAVES 1200u
typedef struct {
    const OutContract *c; const Spans *atoms; Layout layout;
    size_t groups,paragraphs,sections;
    const char *marker;
    size_t cut[FORM_GROUPS+1];
    bool paragraph[FORM_GROUPS],section[FORM_GROUPS];
    size_t nodes,leaves;
    bool *fulfilled;char **result,**obs;
} CoupledLayout;

static bool coupled_available(const CoupledLayout*s){
    return !*s->fulfilled&&s->nodes<FORM_COUPLED_NODES&&s->leaves<FORM_COUPLED_LEAVES;
}
static char *coupled_text(const CoupledLayout*s,size_t first,size_t end){
    ChatBuf b={0};size_t sec=0;bool ok=true;
    for(size_t j=0;j<first;j++)sec+=s->section[j];
    for(size_t j=first;j<end&&ok;j++){
        if(j>first)ok=cb_add(&b,s->paragraph[j]?"\n\n":"\n");
        if(ok&&s->section[j])ok=cb_fmt(&b,"%s %zu\n",s->marker,++sec);
        if(ok&&s->layout==L_BULLET)ok=cb_add(&b,"- ");
        else if(ok&&s->layout==L_NUMBERED)ok=cb_fmt(&b,"%zu. ",j+1);
        char *part=ok?join_atoms(s->atoms,s->cut[j],s->cut[j+1],s->c->english):NULL;
        if(!part){free(b.s);return NULL;}
        ok=cb_add(&b,part);free(part);
    }
    if(!ok){free(b.s);return NULL;}return cb_take(&b);
}
/* Prune only when later realization cannot insert/alter text inside a
 * completed paragraph. Count and lexical rules on the full response
 * are never treated as local rules. */
static bool coupled_paragraph_safe(const OutContract*c){
    if(c->prefix||c->suffix||c->uppercase||c->lowercase||c->no_comma||c->quoted||c->json||
       c->range[OUT_TITLES].active||c->range[OUT_HIGHLIGHTS].active||
       c->range[OUT_UPPER_WORDS].active||c->range[OUT_LOWER_WORDS].active)return false;
    for(size_t i=0;i<c->rule_count;i++){
        const OutRule*r=&c->rules[i];
        if(r->measure==OM_PREFIX||r->measure==OM_SUFFIX||r->measure==OM_POSTSCRIPT||
           r->measure==OM_PARA_START||r->measure==OM_PARA_DIVIDER)return false;
    }
    return true;
}
static bool coupled_paragraph_ok(CoupledLayout*s,size_t a,size_t z,bool*pass){
    *pass=true;
    if(!coupled_paragraph_safe(s->c))return true;
    bool used=false;for(size_t i=0;i<s->c->rule_count;i++)used|=s->c->rules[i].scope==OS_PARAGRAPH;
    if(!used)return true;
    char *part=coupled_text(s,a,z);if(!part)return false;
    Span span={part,part+strlen(part)};
    for(size_t i=0;i<s->c->rule_count&&*pass;i++){
        const OutRule*r=&s->c->rules[i];if(r->scope!=OS_PARAGRAPH)continue;
        size_t actual=0;bool supported=true;
        if(!rule_test(r,span,&actual,&supported)){free(part);return false;}
        *pass=supported&&in_range(&r->range,actual);
    }
    free(part);return true;
}
static bool coupled_boundaries(CoupledLayout*s,size_t j,size_t p,size_t sec,size_t prev){
    if(!coupled_available(s))return true;
    s->nodes++;
    if(j==s->groups){
        if(p!=s->paragraphs||sec!=s->sections)return true;
        bool pass=false;if(!coupled_paragraph_ok(s,prev,j,&pass))return false;
        if(!pass)return true;
        char *v=coupled_text(s,0,j);if(!v)return false;
        s->leaves++;
        bool ok=attempt(s->c,v,s->result,s->obs,s->fulfilled);free(v);return ok;
    }
    size_t remaining=s->groups-j;
    if(p>s->paragraphs||sec>s->sections||s->paragraphs-p>remaining||s->sections-sec>remaining)return true;
    /* Balanced placements are visited first only as a heuristic, never
       as a restriction. Each valid independent placement is reachable. */
    bool pb=s->layout==L_PARAGRAPH||j*s->paragraphs/s->groups+1>p;
    bool sb=s->sections&&j*s->sections/s->groups+1>sec;
    for(size_t x=0;x<2&&coupled_available(s);x++){
        bool para=x?!pb:pb;
        if((s->layout==L_PARAGRAPH&&!para)||(para&&p==s->paragraphs)||
           (!para&&s->paragraphs-p==remaining))continue;
        if(para){bool pass=false;if(!coupled_paragraph_ok(s,prev,j,&pass))return false;if(!pass)continue;}
        s->paragraph[j]=para;
        for(size_t y=0;y<2&&coupled_available(s);y++){
            bool section=y?!sb:sb;
            if((section&&sec==s->sections)||(!section&&s->sections-sec==remaining))continue;
            s->section[j]=section;
            if(!coupled_boundaries(s,j+1,p+para,sec+section,para?j:prev))return false;
        }
    }
    return true;
}
static bool coupled_cuts(CoupledLayout*s,size_t j,size_t a){
    if(!coupled_available(s))return true;
    s->nodes++;
    if(j==s->groups){
        if(a!=s->atoms->n)return true;
        s->paragraph[0]=true;s->section[0]=s->sections!=0;
        return coupled_boundaries(s,1,1,s->sections?1:0,0);
    }
    size_t left=s->groups-j,remain=s->atoms->n-a;
    if(remain<left)return true;
    size_t lo=a+1,hi=s->atoms->n-(left-1),center=a+(remain+left/2)/left;
    if(center<lo)center=lo;
    if(center>hi)center=hi;
    if(left==1)lo=hi=center=s->atoms->n;
    for(size_t offset=0;offset<=hi-lo&&coupled_available(s);offset++){
        size_t candidate[2]={center>=offset?center-offset:0,center+offset};
        for(size_t k=0;k<(offset?2u:1u)&&coupled_available(s);k++){
            size_t z=candidate[k];if(z<lo||z>hi)continue;
            /* Existing group rules are safe only for single, non-header
               item/paragraph scopes with no later text insertion. */
            if(!s->sections&&coupled_paragraph_safe(s->c)&&
               (s->layout==L_PARAGRAPH||s->layout==L_BULLET||s->layout==L_NUMBERED)){
                bool pass=false;if(!group_allowed(s->c,s->atoms,a,z,s->layout,s->c->english,&pass))return false;
                if(!pass)continue;
            }
            s->cut[j]=a;s->cut[j+1]=z;
            if(!coupled_cuts(s,j+1,z))return false;
        }
    }
    return true;
}
static bool coupled_layout(const OutContract*c,const Spans*atoms,bool wrap,char**result,char**obs,bool*fulfilled){
    if(!atoms->n||atoms->n>FORM_ATOMS||*fulfilled)return true;
    SectionLayout sec=section_layout(c);if(!sec.compatible)return true;
    bool paragraph_rule=false,line_rule=false,item_rule=false;
    for(size_t i=0;i<c->rule_count;i++){
        const OutRule*r=&c->rules[i];paragraph_rule|=r->scope==OS_PARAGRAPH||r->measure==OM_PARA_START;
        line_rule|=r->scope==OS_LINE;item_rule|=r->scope==OS_ITEM;
    }
    /* Avoid a second exhaustive walk in the ordinary single-axis case.
       These are independent hierarchy dimensions or scoped predicates. */
    size_t axes=(size_t)(c->range[OUT_PARAGRAPHS].active||paragraph_rule)+
        (size_t)(c->range[OUT_LINES].active||line_rule)+
        (size_t)(c->bullets||c->numbered||c->range[OUT_ITEMS].active||
                 c->range[OUT_BULLETS].active||c->range[OUT_NUMBERED].active||item_rule)+
        (size_t)sec.active;
    if(axes<2&&!paragraph_rule&&!line_rule&&!item_rule)return true;
    CoupledLayout s={.c=c,.atoms=atoms,.marker=sec.marker,.result=result,.obs=obs,.fulfilled=fulfilled};
    const Layout layouts[]={L_PARAGRAPH,L_LINE,L_BULLET,L_NUMBERED};
    for(size_t l=0;l<sizeof layouts/sizeof *layouts&&coupled_available(&s);l++){
        s.layout=layouts[l];bool list=s.layout==L_BULLET||s.layout==L_NUMBERED;
        if(wrap&&s.layout!=L_LINE)continue;
        if(c->bullets&&s.layout!=L_BULLET)continue;
        if(c->numbered&&s.layout!=L_NUMBERED)continue;
        if(list&&!c->bullets&&!c->numbered&&!item_rule&&!c->range[OUT_ITEMS].active&&
           !c->range[OUT_BULLETS].active&&!c->range[OUT_NUMBERED].active)continue;
        size_t max=atoms->n<FORM_GROUPS?atoms->n:FORM_GROUPS;
        for(size_t n=1;n<=max&&coupled_available(&s);n++){
            if(!in_range(&c->range[OUT_ITEMS],list?n:0)||
               !in_range(&c->range[OUT_BULLETS],s.layout==L_BULLET?n:0)||
               !in_range(&c->range[OUT_NUMBERED],s.layout==L_NUMBERED?n:0))continue;
            s.groups=n;
            size_t smin=sec.active?sec.min:0,smax=sec.active?(sec.max<n?sec.max:n):0;
            for(size_t h=smin;h<=smax&&coupled_available(&s);h++){
                if(!in_range(&c->range[OUT_LINES],n+h))continue;
                s.sections=h;
                size_t pmin=s.layout==L_PARAGRAPH?n:1,pmax=n;
                if(c->range[OUT_PARAGRAPHS].active){
                    if(pmin<c->range[OUT_PARAGRAPHS].min)pmin=c->range[OUT_PARAGRAPHS].min;
                    if(pmax>c->range[OUT_PARAGRAPHS].max)pmax=c->range[OUT_PARAGRAPHS].max;
                }
                for(size_t p=pmin;p<=pmax&&coupled_available(&s);p++){
                    s.paragraphs=p;
                    if(!coupled_cuts(&s,0,0))return false;
                }
            }
        }
    }
    return true;
}

bool contract_realize(const OutContract *c,const char *content,char **result,bool *satisfied,char **observation){
    *result=*observation=NULL;*satisfied=false;
    char *surface=case_surface(c,content);if(!surface)return false;
    bool ok=attempt(c,surface,result,observation,satisfied);
    if(!ok||*satisfied||c->contradictory||c->unparsed_constraint||c->json||protected_surface(content)){free(surface);return ok;}
    FormIndex i={0};if(!index_build((Span){surface,surface+strlen(surface)},&i)){free(surface);goto fail;}
    const Spans *atoms=&i.scope[OS_SENTENCE];
    if(i.scope[OS_ITEM].n==i.scope[OS_LINE].n&&i.scope[OS_ITEM].n)atoms=&i.scope[OS_ITEM];
    /* Purely structural regrouping must not discard mixed list markers.
     * A normal unpunctuated multiline document retains its lines. */
    else if(i.scope[OS_ITEM].n){index_free(&i);free(surface);return true;}
    else if(atoms->n<i.scope[OS_LINE].n)atoms=&i.scope[OS_LINE];
    if(i.limited||!atoms->n||atoms->n>FORM_ATOMS){index_free(&i);free(surface);return true;}
    bool layout_requested=c->bullets||c->numbered||c->range[OUT_PARAGRAPHS].active||c->range[OUT_LINES].active||c->range[OUT_ITEMS].active||c->range[OUT_NUMBERED].active||c->range[OUT_BULLETS].active;
    for(size_t j=0;j<c->rule_count;j++)if(c->rules[j].scope==OS_PARAGRAPH||c->rules[j].scope==OS_LINE||c->rules[j].scope==OS_ITEM||c->rules[j].measure>=OM_SECTION)layout_requested=true;
    if(!layout_requested){index_free(&i);free(surface);return true;}
    Layout choices[]={L_PARAGRAPH,L_LINE,L_BULLET,L_NUMBERED};size_t budget=FORM_BUDGET;
    for(size_t l=0;l<sizeof(choices)/sizeof(*choices)&&ok&&!*satisfied&&budget;l++){
        Layout layout=choices[l];if(c->bullets&&layout!=L_BULLET)continue;if(c->numbered&&layout!=L_NUMBERED)continue;
        /* A list is a requested form, not an opportunistic way to add
         * words/numbers. Without list intent do not introduce markers. */
        bool list=layout==L_BULLET||layout==L_NUMBERED;
        if(list&&!c->bullets&&!c->numbered&&!c->range[OUT_ITEMS].active&&!c->range[OUT_BULLETS].active&&!c->range[OUT_NUMBERED].active){bool per=false;for(size_t j=0;j<c->rule_count;j++)per|=c->rules[j].scope==OS_ITEM;if(!per)continue;}
        size_t max=atoms->n<FORM_GROUPS?atoms->n:FORM_GROUPS;
        for(size_t n=1;n<=max&&ok&&!*satisfied&&budget;n++){
            if(!in_range(&c->range[OUT_LINES],n)||!in_range(&c->range[OUT_ITEMS],list?n:0)||!in_range(&c->range[OUT_BULLETS],layout==L_BULLET?n:0)||!in_range(&c->range[OUT_NUMBERED],layout==L_NUMBERED?n:0))continue;
            if(layout==L_PARAGRAPH&&!in_range(&c->range[OUT_PARAGRAPHS],n))continue;
            size_t cut[FORM_GROUPS+1];bool found=false;
            ok=partition(c,atoms,n,layout,c->english,cut,&budget,&found,0);if(!ok||!found)continue;
            for(size_t paragraphs=1;paragraphs<=n&&ok&&!*satisfied;paragraphs++){
                if(layout==L_PARAGRAPH&&paragraphs!=n)continue;
                if(!in_range(&c->range[OUT_PARAGRAPHS],paragraphs))continue;
                char *v=layout_text(atoms,cut,n,layout,paragraphs,c->english);if(!v){ok=false;break;}
                ok=attempt(c,v,result,observation,satisfied);free(v);
            }
        }
    }
    if(ok&&!*satisfied&&section_layout(c).active)ok=extended_layout(c,atoms,false,false,result,observation,satisfied);
    if(ok&&!*satisfied)ok=coupled_layout(c,atoms,false,result,observation,satisfied);
    if(ok&&!*satisfied){
        Spans refined={0};bool limited=false;
        ok=refine_atoms(atoms,&refined,&limited);
        if(ok&&!limited&&refined.n>atoms->n)ok=extended_layout(c,&refined,true,false,result,observation,satisfied);
        if(ok&&!*satisfied&&!limited&&refined.n>atoms->n)ok=coupled_layout(c,&refined,false,result,observation,satisfied);
        free(refined.v);
    }
    if(ok&&!*satisfied&&i.scope[OS_LINE].n==1&&c->range[OUT_LINES].active&&!c->bullets&&!c->numbered&&!c->range[OUT_ITEMS].active&&
       !c->range[OUT_BULLETS].active&&!c->range[OUT_NUMBERED].active){
        Spans wrapped={0};bool limited=false;
        ok=wrapping_atoms(atoms,&wrapped,&limited);
        if(ok&&!limited&&wrapped.n>atoms->n)ok=extended_layout(c,&wrapped,true,true,result,observation,satisfied);
        if(ok&&!*satisfied&&!limited&&wrapped.n>atoms->n)ok=coupled_layout(c,&wrapped,true,result,observation,satisfied);
        free(wrapped.v);
    }
    index_free(&i);free(surface);if(!ok)goto fail;return true;
fail:free(*result);free(*observation);*result=*observation=NULL;return false;
}

/* Product search over complete meaning-preserving alternatives. The default
 * is tried first; remaining paths are bounded, not asserted exhaustive when
 * the budget expires. The independent serialized-text oracle accepts a path. */
/* 選択可能な表現を横断して、独立した計測軸を同時に閉じる。
 * Each slot is a count predicate certified additive over the supplied
 * whitespace joins. Unsupported constraints remain checked only by the
 * full verifier; they must never become a pruning assumption. */
#define FORM_SEARCH_AXES (4u+OUT_RULE_MAX)
#define FORM_SEARCH_MEMO 4096u
typedef struct {uint64_t hash;size_t depth;bool used;size_t total[FORM_SEARCH_AXES];} SurfaceMemo;
typedef struct {
    const OutContract *c;const SurfacePlan *p;
    size_t pick[SURFACE_UNITS],nodes,leaves,axes;
    size_t measure[SURFACE_UNITS][SURFACE_ALTS][FORM_SEARCH_AXES];
    size_t lo[SURFACE_UNITS+1][FORM_SEARCH_AXES],hi[SURFACE_UNITS+1][FORM_SEARCH_AXES];
    OutRange goal[FORM_SEARCH_AXES];int source[FORM_SEARCH_AXES];bool full_additive,pass;
    SurfaceMemo *memo;
    char *base,*result,*obs;
} SurfaceSearch;
/* Nonnegative sum bounds saturate rather than wrap on large supplied
 * lengths or an unbounded count; every pruning comparison is sound. */
static size_t surface_sum(size_t a,size_t b){return SIZE_MAX-a<b?SIZE_MAX:a+b;}
static bool surface_leaf(SurfaceSearch *s){
    ChatBuf b={0};
    for(size_t i=0;i<s->p->n;i++){
        const SurfaceUnit *u=&s->p->units[i];
        if(!cb_add(&b,u->join?u->join:"")||!cb_add(&b,u->alt[s->pick[i]])){free(b.s);return false;}
    }
    if(b.n>CHAT_DOCUMENT_MAX){free(b.s);return true;}
    char *raw=cb_take(&b),*out=NULL,*obs=NULL;bool pass=false;if(!raw)return false;
    bool ok=contract_realize(s->c,raw,&out,&pass,&obs);
    if(ok&&(pass||!s->base)){free(s->base);free(s->result);free(s->obs);s->base=raw;s->result=out;s->obs=obs;s->pass=pass;raw=out=obs=NULL;}
    free(raw);free(out);free(obs);return ok;
}
static uint64_t surface_hash(const SurfaceSearch*s,size_t depth,const size_t*total){
    uint64_t h=UINT64_C(1469598103934665603)^(uint64_t)depth;
    for(size_t k=0;k<s->axes;k++)h=(h^(uint64_t)total[k])*UINT64_C(1099511628211);
    return h;
}
static bool surface_memo(SurfaceSearch*s,size_t depth,const size_t*total,bool insert){
    if(!s->memo)return false;
    uint64_t h=surface_hash(s,depth,total);size_t slot=h%FORM_SEARCH_MEMO;
    for(size_t n=0;n<12;n++,slot=(slot+1)%FORM_SEARCH_MEMO){
        SurfaceMemo*m=&s->memo[slot];
        if(!m->used){
            if(insert){m->hash=h;m->depth=depth;m->used=true;memcpy(m->total,total,s->axes*sizeof *total);}
            return false;
        }
        if(m->hash==h&&m->depth==depth&&!memcmp(m->total,total,s->axes*sizeof *total))return true;
    }
    return false; /* Saturated bucket: lose optimization, not a path. */
}
static bool surface_walk(SurfaceSearch *s,size_t i,const size_t *total,bool changed){
    if(s->pass||s->nodes>=32768||s->leaves>=2048)return true;
    s->nodes++;
    for(size_t k=0;k<s->axes;k++){
        const OutRange *r=&s->goal[k];
        if(surface_sum(total[k],s->hi[i][k])<r->min||surface_sum(total[k],s->lo[i][k])>r->max)return true;
    }
    if(i==s->p->n){
        if(!changed)return true;
        s->leaves++;return surface_leaf(s);
    }
    if(surface_memo(s,i,total,false))return true;
    const SurfaceUnit *u=&s->p->units[i];
    for(size_t a=0;a<u->count&&!s->pass&&s->nodes<32768&&s->leaves<2048;a++){
        /* Identical expressions are no additional search path. */
        bool duplicate=false;for(size_t b=0;b<a;b++)if(!strcmp(u->alt[a],u->alt[b]))duplicate=true;
        if(duplicate)continue;
        size_t next[FORM_SEARCH_AXES]={0};
        for(size_t k=0;k<s->axes;k++)next[k]=surface_sum(total[k],s->measure[i][a][k]);
        s->pick[i]=a;if(!surface_walk(s,i+1,next,changed||a!=0))return false;
    }
    /* Only a fully explored count-equivalent state is memoized. A
       budget-truncated or structurally non-equivalent state is not. */
    if(!s->pass&&s->nodes<32768&&s->leaves<2048)surface_memo(s,i,total,true);
    return true;
}
static bool surface_axis(SurfaceSearch*s,int source,const OutRange*r){
    if(s->axes==FORM_SEARCH_AXES)return false;
    s->source[s->axes]=source;s->goal[s->axes++]=*r;return true;
}
static bool surface_setup(SurfaceSearch*s){
    const OutContract*c=s->c;const SurfacePlan*p=s->p;
    bool stable=!c->json&&!c->quoted&&!c->prefix&&!c->suffix&&!c->uppercase&&!c->lowercase&&
        !c->bullets&&!c->numbered&&!c->no_comma&&!c->contradictory&&!c->unparsed_constraint;
    static const int units[]={OUT_WORDS,OUT_LETTERS,OUT_DIGITS,OUT_CHARACTERS};
    for(size_t j=0;j<OUT_UNITS;j++)if(c->range[j].active){
        bool known=false;for(size_t k=0;k<sizeof units/sizeof *units;k++)known|=j==(size_t)units[k];
        if(!known)stable=false;
    }
    for(size_t j=0;j<c->rule_count;j++){
        const OutRule*r=&c->rules[j];
        if(r->scope!=OS_ALL||(r->measure!=OM_WORD&&r->measure!=OM_CHAR&&r->measure!=OM_TEXT))stable=false;
    }
    /* Whitespace separators force independent Unicode word boundaries.
       A leading nonempty join is also counted for character constraints. */
    size_t max_bytes=0;bool valid_utf8=true;
    for(size_t i=0;i<p->n;i++){
        const SurfaceUnit*u=&p->units[i];
        if(!u->count||u->count>SURFACE_ALTS)return false;
        size_t max_alt=0;
        if(i&&(!u->join||!*u->join))stable=false;
        if(u->join)for(const unsigned char*j=(const unsigned char*)u->join;*j;j++)if(!isspace(*j))stable=false;
        for(size_t a=0;a<u->count;a++){
            if(!u->alt[a])return false;
            if(!*u->alt[a]||protected_surface(u->alt[a]))stable=false;
            size_t bytes=strlen(u->alt[a]);if(bytes>max_alt)max_alt=bytes;
            valid_utf8&=chat_utf8(u->alt[a]);
        }
        max_bytes=surface_sum(max_bytes,surface_sum(max_alt,u->join?strlen(u->join):0));
    }
    if(!stable)return true; /* preserve exhaustive verified fallback */
    s->full_additive=valid_utf8&&max_bytes<=FORM_SPANS;
    for(size_t j=0;j<sizeof units/sizeof *units;j++)
        if(c->range[units[j]].active&&!surface_axis(s,units[j],&c->range[units[j]]))return false;
    for(size_t j=0;j<c->rule_count;j++){
        /* The existing measurement contract proves whether a literal is
           separable. Multiword literals are not automatically separable. */
        size_t n=0;bool supported=false;
        if(!contract_measure_literal(&c->rules[j],"",&n,&supported))return false;
        if(supported){if(c->rules[j].range.active&&!surface_axis(s,-(int)j-1,&c->rules[j].range))return false;}
        else s->full_additive=false;
    }
    /* Fill valid axes, removing only an unsupported axis when token
       measurement cannot be certified on some alternative. */
    for(size_t k=0;k<s->axes;){
        bool valid=true;int id=s->source[k];
        for(size_t i=0;i<p->n&&valid;i++){
            const SurfaceUnit*u=&p->units[i];
            size_t join_chars=0;if(u->join)join_chars=strlen(u->join); /* ASCII whitespace */
            for(size_t a=0;a<u->count;a++){
                const char*raw=u->alt[a];size_t v=0;
                if(id>=0){
                    size_t values[OUT_UNITS]={0};bool words,letters,cs;
                    lexical_metrics((Span){raw,raw+strlen(raw)},values,&words,&letters,&cs);
                    if(!metric_valid(id,words,letters,cs)){valid=false;break;}
                    v=values[id];if(id==OUT_CHARACTERS)v=surface_sum(v,join_chars);
                }else{
                    bool supported=false;
                    if(!contract_measure_literal(&c->rules[-id-1],raw,&v,&supported))return false;
                    if(!supported){valid=false;break;}
                }
                s->measure[i][a][k]=v;
            }
        }
        if(valid){k++;continue;}
        s->full_additive=false;s->axes--;
        s->goal[k]=s->goal[s->axes];s->source[k]=s->source[s->axes];
    }
    for(size_t i=p->n;i>0;i--)for(size_t k=0;k<s->axes;k++){
        size_t lo=SIZE_MAX,hi=0;
        for(size_t a=0;a<p->units[i-1].count;a++){
            size_t v=s->measure[i-1][a][k];if(v<lo)lo=v;if(v>hi)hi=v;
        }
        s->lo[i-1][k]=surface_sum(s->lo[i][k],lo);s->hi[i-1][k]=surface_sum(s->hi[i][k],hi);
    }
    if(s->full_additive&&s->axes){
        /* Memo allocation is optional; the independently bounded walk
           still works when memory is not available. */
        s->memo=calloc(FORM_SEARCH_MEMO,sizeof *s->memo);
    }
    return true;
}
bool contract_compose(const OutContract *c,const SurfacePlan *p,char **base,char **result,bool *satisfied,char **observation){
    *base=*result=*observation=NULL;*satisfied=false;
    if(!p->n||p->n>SURFACE_UNITS)return false;
    SurfaceSearch *s=calloc(1,sizeof *s);if(!s)return false;s->c=c;s->p=p;
    bool ok=surface_setup(s);
    if(ok)ok=surface_leaf(s);
    const size_t zero[FORM_SEARCH_AXES]={0};
    if(ok&&!s->pass&&c->handled&&!c->contradictory&&!c->unparsed_constraint)ok=surface_walk(s,0,zero,false);
    if(ok&&s->base){
        *base=s->base;*result=s->result;*observation=s->obs;*satisfied=s->pass;
    }else {ok=false;free(s->base);free(s->result);free(s->obs);}
    free(s->memo);free(s);return ok;
}

