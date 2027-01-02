/* SPDX-License-Identifier: Apache-2.0 */
/* 出力意味制約の構文座標。数・対象単位・量化・所有者・作用域を
 * 独立に解析し、既存の OutContract に投影する。入力の記述内容を
 * 出力命令へ昇格させず、完全に消費できた構文だけを採用する。
 * 参照: Cambridge English Grammar Today (imperative clauses, at least);
 * Universal Dependencies syntax (coordination, nominal and clausal roles).
 * 評価器や個別設問には依存しない。 */
typedef struct { const char *text; int value; } OgTerm;
typedef struct { OutScope scope; int unit; OutRange range; } OgCount;
static const char *og_space(const char *p){
    while(*p==' '||*p=='\t')p++;
    return p;
}
static bool og_take(const char **p,const char *text){
    if(!at(*p,text))return false;
    *p+=strlen(text);
    return true;
}
static int og_select(const char **p,const OgTerm *terms,size_t n){
    for(size_t i=0;i<n;i++){
        const char *q=*p;
        if(og_take(&q,terms[i].text)){
            unsigned char c=(unsigned char)*q;
            if(c&& (isalnum(c)||c=='_'||c>=128) &&
                terms[i].text[strlen(terms[i].text)-1]!=' ')continue;
            *p=og_space(q);
            return terms[i].value;
        }
    }
    return -1;
}
#define OG_PICK(p,a) og_select(p,a,sizeof(a)/sizeof(*(a)))
static const OgTerm og_units[]={
    {"numbered list entries",OUT_NUMBERED},{"numbered list entry",OUT_NUMBERED},
    {"numbered list items",OUT_NUMBERED},{"numbered list item",OUT_NUMBERED},
    {"bulleted list items",OUT_BULLETS},{"bulleted list item",OUT_BULLETS},
    {"bullet points",OUT_BULLETS},{"bullet point",OUT_BULLETS},
    {"list entries",OUT_ITEMS},{"list entry",OUT_ITEMS},{"list items",OUT_ITEMS},{"list item",OUT_ITEMS},
    {"uppercase words",OUT_UPPER_WORDS},{"uppercase word",OUT_UPPER_WORDS},
    {"lowercase words",OUT_LOWER_WORDS},{"lowercase word",OUT_LOWER_WORDS},
    {"capitalized words",OUT_UPPER_WORDS},
    {"paragraphs",OUT_PARAGRAPHS},{"paragraph",OUT_PARAGRAPHS},
    {"sentences",OUT_SENTENCES},{"sentence",OUT_SENTENCES},
    {"characters",OUT_CHARACTERS},{"character",OUT_CHARACTERS},
    {"letters",OUT_LETTERS},{"letter",OUT_LETTERS},{"digits",OUT_DIGITS},{"digit",OUT_DIGITS},
    {"words",OUT_WORDS},{"word",OUT_WORDS},{"lines",OUT_LINES},{"line",OUT_LINES},
    {"bullets",OUT_BULLETS},{"bullet",OUT_BULLETS},
    {"placeholders",OUT_PLACEHOLDERS},{"placeholder",OUT_PLACEHOLDERS},
    {"highlighted sections",OUT_HIGHLIGHTS},{"highlighted section",OUT_HIGHLIGHTS},
    {"titles",OUT_TITLES},{"title",OUT_TITLES}
};
static const OgTerm og_owners[]={
    {"your entire response",OS_ALL},{"your entire answer",OS_ALL},
    {"the entire response",OS_ALL},{"the entire answer",OS_ALL},
    {"your response",OS_ALL},{"the response",OS_ALL},{"your answer",OS_ALL},{"the answer",OS_ALL},
    {"your output",OS_ALL},{"the output",OS_ALL},{"your reply",OS_ALL},{"the reply",OS_ALL},
    {"your text",OS_ALL},{"the text",OS_ALL},{"your result",OS_ALL},{"the result",OS_ALL},
    {"each sentence",OS_SENTENCE},{"every sentence",OS_SENTENCE},
    {"each paragraph",OS_PARAGRAPH},{"every paragraph",OS_PARAGRAPH},
    {"each line",OS_LINE},{"every line",OS_LINE},
    {"each list item",OS_ITEM},{"every list item",OS_ITEM},
    {"each bullet point",OS_ITEM},{"every bullet point",OS_ITEM}
};
static const OgTerm og_modes[]={
    {"no fewer than ",1},{"not fewer than ",1},{"not less than ",1},{"no less than ",1},
    {"a minimum of ",1},{"at a minimum ",1},{"at least ",1},
    {"no greater than ",2},{"not greater than ",2},{"not more than ",2},{"no more than ",2},
    {"a maximum of ",2},{"at a maximum ",2},{"at most ",2},{"up to ",2},
    {"strictly less than ",3},{"less than ",3},{"fewer than ",3},{"under ",3},
    {"strictly more than ",4},{"more than ",4},{"greater than ",4},{"over ",4},
    {"between ",5},{"exactly ",0},{"precisely ",0},{"only ",0}
};
static bool og_range(const char **cursor,OutRange *out,int default_mode){
    const char *p=*cursor;
    int mode=OG_PICK(&p,og_modes);if(mode<0)mode=default_mode;
    size_t a=0,b=0;
    if(!quantity(&p,&a))return false;
    p=og_space(p);
    if(mode==5){
        if(!og_take(&p,"and ")&&!og_take(&p,"to "))return false;
        if(!quantity(&p,&b))return false;
        p=og_space(p);
    }
    OutRange range={a,a,true};
    if(mode==1)range.max=SIZE_MAX;
    else if(mode==2)range.min=0;
    else if(mode==3){range.min=0;range.max=a?a-1:0;if(!a)range.min=1;}
    else if(mode==4){range.min=a+1;range.max=SIZE_MAX;}
    else if(mode==5)range.max=b;
    *cursor=p;*out=range;return true;
}
static bool og_owner_tail(const char **cursor,OutScope *scope){
    const char *p=*cursor;
    if(!og_take(&p,"in ")&&!og_take(&p,"of ")&&!og_take(&p,"for "))return false;
    int owner=OG_PICK(&p,og_owners);if(owner<0)return false;
    *scope=(OutScope)owner;*cursor=p;return true;
}
static bool og_modal(const char **p){
    static const OgTerm modals[]={
        {"is required to ",1},{"are required to ",1},{"is to ",1},{"are to ",1},
        {"needs to ",1},{"need to ",1},{"has to ",1},{"have to ",1},
        {"must ",1},{"should ",1},{"shall ",1}
    };
    return OG_PICK(p,modals)>=0;
}
static bool og_terminal(const char *p){
    static const OgTerm tails[]={{"in total",1},{"altogether",1},{"overall",1},{"long",1}};
    p=og_space(p);
    if(!*p)return true;
    return OG_PICK(&p,tails)>=0&&!*p;
}
static bool og_count_subject(const char *p,OgCount *x){
    /* [number of UNIT] [OWNER] [MODAL] [COPULA] [RANGE]. */
    if(!og_take(&p,"the number of ")&&!og_take(&p,"number of "))return false;
    int unit=OG_PICK(&p,og_units);if(unit<0)return false;
    OutScope scope=OS_ALL;
    if(!og_owner_tail(&p,&scope))return false;
    if(!og_modal(&p))return false;
    if(!og_take(&p,"be ")&&!og_take(&p,"equal ")&&!og_take(&p,"equal to "))return false;
    if(og_take(&p,"equal to ")){}
    OutRange range={0};if(!og_range(&p,&range,0)||!og_terminal(p))return false;
    *x=(OgCount){scope,unit,range};return true;
}
static bool og_count_limit(const char *p,OgCount *x){
    /* 明示的な上限・下限・等値操作。limit は上限であり等値でない。 */
    static const OgTerm ops[]={{"limit ",2},{"restrict ",2},{"cap ",2},{"set ",0},{"keep ",0}};
    int mode=OG_PICK(&p,ops);if(mode<0)return false;
    bool number=og_take(&p,"the number of ")||og_take(&p,"number of ");
    OutScope scope=OS_ALL;int unit=-1;
    if(number){unit=OG_PICK(&p,og_units);if(unit<0||!og_owner_tail(&p,&scope))return false;}
    else{
        int owner=OG_PICK(&p,og_owners);if(owner<0)return false;scope=(OutScope)owner;
    }
    if(!og_take(&p,"to ")&&!og_take(&p,"at "))return false;
    OutRange range={0};if(!og_range(&p,&range,mode))return false;
    if(!number){unit=OG_PICK(&p,og_units);if(unit<0)return false;}
    if(!og_terminal(p))return false;
    *x=(OgCount){scope,unit,range};return true;
}
static bool og_count_predicate(const char *p,OgCount *x){
    static const OgTerm verbs[]={
        {"be limited to ",2},{"be restricted to ",2},{"be capped at ",2},
        {"have a length of ",0},{"have a total of ",0},{"contain a total of ",0},
        {"consist of ",0},{"comprise ",0},{"contain ",0},{"include ",0},{"have ",0},{"be ",0}
    };
    int owner=OG_PICK(&p,og_owners);if(owner<0||!og_modal(&p))return false;
    int mode=OG_PICK(&p,verbs);if(mode<0)return false;
    OutRange range={0};if(!og_range(&p,&range,mode))return false;
    int unit=OG_PICK(&p,og_units);if(unit<0||!og_terminal(p))return false;
    *x=(OgCount){(OutScope)owner,unit,range};return true;
}
static bool og_apply_count(OutContract *c,const OgCount *x){
    if(x->scope!=OS_ALL){
        OutRule rule={x->scope,OM_UNIT,x->unit,NULL,x->range};
        return rule_insert(c,&rule,false);
    }
    if(x->range.min&&x->range.min<=x->range.max){
        if(x->unit==OUT_BULLETS)c->bullets=true;
        if(x->unit==OUT_NUMBERED)c->numbered=true;
    }
    return range_add(c,x->unit,x->range.min,x->range.max);
}
static bool og_lexical(const char *p,OutContract *c){
    /* 字句を主語にした頻度制約。引用・文字種・所有者の意味を
       保持し、一般の「語について説明せよ」と区別する。 */
    static const OgTerm types[]={
        {"the exact phrase ",OM_WORD},{"the phrase ",OM_WORD},{"the word ",OM_WORD},
        {"the character ",OM_CHAR},{"the letter ",OM_CHAR},{"the substring ",OM_TEXT},
        {"the exact text ",OM_TEXT}
    };
    int measure=OG_PICK(&p,types);if(measure<0)return false;
    char *value=NULL;const char *tail=NULL;
    if(!lexical_operand(p,measure!=OM_TEXT,&value,&tail))return false;
    bool ok=false;
    p=tail;
    OutScope scope=OS_ALL;
    bool preowner=og_owner_tail(&p,&scope);
    if(!og_modal(&p))goto done;
    bool negative=og_take(&p,"not ")||og_take(&p,"never ");
    static const OgTerm verbs[]={{"be present ",1},{"be included ",1},{"be used ",1},{"appear ",1},{"occur ",1}};
    if(OG_PICK(&p,verbs)<0)goto done;
    /* Find a terminal ownership coordinate outside the literal. */
    const char *bound=NULL;
    OutScope terminal=OS_ALL;
    for(const char *z=p;*z;z++){
        if(z!=p&&z[-1]!=' ')continue;
        const char *q=z;OutScope candidate=OS_ALL;
        if(og_owner_tail(&q,&candidate)&&!*q){bound=z;terminal=candidate;break;}
    }
    if(!preowner&&!bound)goto done;
    if(preowner&&bound&&terminal!=scope)goto done;
    if(bound)scope=terminal;
    char *raw=bound?chat_slice(p,(size_t)(bound-p)):chat_dup(p);
    char *freq=raw?chat_trim(raw):NULL;free(raw);
    if(!freq)goto done;
    OutRange range={0};
    if(negative){ok=!*freq;range=(OutRange){0,0,true};}
    else ok=repetitions(freq,&range);
    free(freq);
    if(measure==OM_CHAR){
        size_t n=0;for(const unsigned char *q=(const unsigned char*)value;*q;q++)if((*q&0xc0)!=0x80)n++;
        if(n!=1)ok=false;
    }
    if(ok){OutRule rule={scope,(OutMeasure)measure,0,value,range};ok=rule_insert(c,&rule,false);}
done:
    free(value);return ok;
}
static bool og_parse(OutContract *c,const char *raw){
    const char *p=raw;
    if(og_take(&p,"please ")){}
    if(og_take(&p,"make sure that ")||og_take(&p,"ensure that ")){}
    OgCount count={0};
    if(og_count_subject(p,&count)||og_count_limit(p,&count)||og_count_predicate(p,&count))
        return og_apply_count(c,&count);
    return og_lexical(p,c);
}
#undef OG_PICK
