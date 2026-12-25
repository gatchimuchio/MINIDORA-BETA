/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Scoped explicit-relation reading. No statement is persisted; the literal
 * sentence remains the document for each evidence item. */
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static const char *find_ci(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool suffix(char *s,const char *p){size_t n=strlen(s),m=strlen(p);if(n<m||!at(s+n-m,p))return false;s[n-m]=0;return true;}
static void trim(char *s){char *t=chat_trim(s);if(t){memmove(s,t,strlen(t)+1);free(t);}}
static void strip_article(char *s){if(at(s,"the ")){memmove(s,s+4,strlen(s+4)+1);trim(s);}}
/* An explicitly nominal assertion is shared by supplied-text and
 * retrieved-text reading. Bibliographic annotations are not entity names.
 * Only short conventional bracket references are removable; qualifiers,
 * arbitrary bracketed contents and incomplete clauses remain unparsed. */
static bool nominal_annotation(char *s){
    char *w=s;
    for(char *r=s;*r;){
        if(*r!='['){*w++=*r++;continue;}
        char *z=strchr(r+1,']');if(!z||z==r+1||z-r>7)return false;
        bool numeric=isdigit((unsigned char)r[1])!=0;
        if(!numeric&&z-r>3)return false;
        for(char *q=r+1;q<z;q++)if(numeric?!isdigit((unsigned char)*q):!isalpha((unsigned char)*q))return false;
        r=z+1;
    }
    *w=0;return true;
}
static bool nominal_scope(const char*s){
    static const char*const blocked[]={"if","unless","whether","although","not","never","no","former","alleged","allegedly","possibly","probably","perhaps","might","would","could","should","may","said","says","claimed","claims","reported","reportedly","thought","believed","supposed","denied","instead","rather","neither","nor","or"};
    if(strpbrk(s,";:!?\"[]()\r\n")||chat_contains(s,"...")||chat_contains(s,"…")||chat_contains(s,"“")||chat_contains(s,"”")||chat_contains(s,"n't"))return false;
    for(size_t j=0;j<sizeof blocked/sizeof *blocked;j++)if(chat_ascii_word_match(s,blocked[j]))return false;
    return true;
}
static bool nominal_operand(const char*s){
    if(!*s||strlen(s)>220||!nominal_scope(s)||strchr(s,',')||strchr(s,'.'))return false;
    static const char*const bad[]={"and","which","who","that","because","when","while","where","is","are","was","were","be","been","being","has","have","had","will","shall","did","does","do","he","she","it","they","we","you","I","there","its","their","his","her","my","our","your","with","by","from","in","at","on","to"};
    for(size_t j=0;j<sizeof bad/sizeof *bad;j++)if(chat_ascii_word_match(s,bad[j]))return false;
    return true;
}
static const char *nominal_property(const Knowledge*k,const char*s){
    for(size_t j=0;j<k->alias_count;j++){
        const Alias*a=&k->aliases[j];
        if(!strncmp(a->kind,"relation",8)&&(chat_equal(a->alias,s)||chat_equal(a->canonical,s)))return a->canonical;
    }
    return NULL;
}
/* Split independent conjuncts of the same property complement. Unknown
 * noun labels are not asserted; the known ones keep their shared owner.
 * The literal statement remains the evidence, not a rewritten sentence. */
static bool nominal_properties(const Knowledge*k,Knowledge*out,char*props,const char*owner,const char*value,const char*raw){
    const char *keys[16]={0};size_t n=0;
    strip_article(props);
    for(char*p=props;p&&*p;){
        char*z=(char*)find_ci(p," and ");if(z){*z=0;z+=5;}
        trim(p);strip_article(p);
        if(!nominal_operand(p)||strlen(p)>100||n==16)return false;
        const char *key=nominal_property(k,p);if(key){
            bool dup=false;for(size_t j=0;j<n;j++)if(chat_equal(keys[j],key))dup=true;
            if(!dup)keys[n++]=key;
        }
        p=z;
    }
    bool parsed=false;
    for(size_t j=0;j<n;j++)if(kb_add(out,kb_alias(k,"entity",owner),keys[j],value,false,"利用者提示資料",raw))parsed=true;
    return parsed;
}
bool passage_nominal_facts(const Knowledge*k,Knowledge*out,const char*text,const char*raw){
    char*s=chat_trim(text);if(!s)return false;
    if(!nominal_annotation(s)||!nominal_scope(s)){free(s);return false;}
    suffix(s,".");trim(s);
    char *a=NULL,*r=NULL,*v=NULL;bool parsed=false;
    /* Reverse copular identity and apposition: V is the R of A;
       V, R of A (encyclopedic nominal clause), or V, R of A, ... */
    const char *be=find_ci(s," is "),*comma=strchr(s,',');
    const char*pred=NULL,*end=s+strlen(s);
    if(be&&(!comma||be<comma)){pred=be+4;v=chat_slice(s,(size_t)(be-s));}
    else if(comma){pred=comma+1;v=chat_slice(s,(size_t)(comma-s));const char*close=strchr(pred,',');if(close)end=close;}
    if(pred&&v){
        while(pred<end&&isspace((unsigned char)*pred))pred++;
        if(at(pred,"the "))pred+=4;
        const char *of=find_ci(pred," of ");
        if(of&&of<end&&of>pred){
            r=chat_slice(pred,(size_t)(of-pred));a=chat_slice(of+4,(size_t)(end-of-4));
            if(a&&r){trim(v);trim(a);strip_article(a);
                if(nominal_operand(v)&&nominal_operand(a))parsed=nominal_properties(k,out,r,a,v,raw);
            }
        }
    }
    free(a);free(r);free(v);free(s);return parsed;
}
bool passage_fact(const Knowledge *k,Knowledge *out,const char *raw){
    char *s=chat_trim(raw);if(!s)return false;
    if(strchr(s,'?')||chat_contains(s,"？")){free(s);return false;}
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
        /* A clause in reported/conditional scope or an actual event is
           not a timeless affirmative property just because it has の/は. */
        const char*blocked[]={"もし","なら","場合","ので","と述べ","と言っ","と報告","かもしれ","と思","予定"};
        for(size_t i=0;i<sizeof blocked/sizeof *blocked;i++)if(chat_contains(s,blocked[i]))goto done;
        EventFrame event={0};bool event_found=event_parse(k,raw,&event)&&event.ask==-2;
        event_frame_free(&event);if(event_found)goto done;
        const char *wa=strstr(s,"は");if(!wa)wa=strstr(s,"が");
        if(wa){
            char *left=chat_slice(s,(size_t)(wa-s));v=chat_trim(wa+3);
            if(!left)goto done;
            const char *n=NULL,*p=left;while((p=strstr(p,"の"))){n=p;p+=3;}
            if(n&&n==left+3&&(!strncmp(left,"この",6)||!strncmp(left,"その",6)||!strncmp(left,"あの",6)||!strncmp(left,"どの",6)))n=NULL;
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
    free(a);free(r);free(v);free(s);
    return ok||passage_nominal_facts(k,out,raw,raw);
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
        if(passage_fact(k,&t->facts,parts[i]))t->parsed++;else t->skipped++;
        free(parts[i]);
    }
    return true;
}

/* A reading task is a document owner and a question, not an instruction
 * embedded in a passage. A new header replaces that owner; later questions
 * can use the same reading session without copying it to public queries. */
bool passage_header(const char *input){
    const char *const heads[]={"Passage:","Text:","資料：","資料:","文章：","文章:"};
    for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(input,heads[i]))return true;
    return false;
}
static const char *passage_question_marker(const char *input,const char *start,size_t *marker_width){
    const char *const markers[]={"Question:","質問：","質問:"};
    const char *stop=NULL;size_t width=0;
    /* Explicit line boundary takes precedence over inline labels. */
    for(const char *p=start;*p;p++)if(p==start||p[-1]=='\n'){
        for(size_t i=0;i<3;i++)if(at(p,markers[i])){stop=p;width=strlen(markers[i]);}
    }
    if(!stop&&at(input,"Passage:"))for(size_t i=0;i<3;i++){
        const char *z=find_ci(start,markers[i]);if(z&&(!stop||z<stop)){stop=z;width=strlen(markers[i]);}
    }
    /* Legacy one-line Text/資料 questions are one-shot operations. A
       separate question line explicitly opens the retained reading scope. */
    if(!stop)return NULL;
    *marker_width=width;return stop;
}
const char *passage_question_payload(const char *input){
    const char *const headers[]={"Passage:","Text:","資料：","資料:","文章：","文章:"};
    for(size_t i=0;i<sizeof(headers)/sizeof(*headers);i++)if(at(input,headers[i])){
        size_t width=0;const char *p=passage_question_marker(input,input+strlen(headers[i]),&width);return p?p+width:NULL;
    }return NULL;
}
bool passage_request(const char *input,char **body,char **question,bool *handled){
    *body=*question=NULL;*handled=false;
    const char *const headers[]={"Passage:","Text:","資料：","資料:","文章：","文章:"};
    const char *start=NULL;for(size_t i=0;i<6;i++)if(at(input,headers[i])){start=input+strlen(headers[i]);break;}
    if(!start)return true;
    size_t width=0;const char *stop=passage_question_marker(input,start,&width);
    if(!stop)return true;
    *handled=true;char *raw=chat_slice(start,(size_t)(stop-start));
    if(!raw)return false;
    *body=chat_trim(raw);free(raw);*question=chat_trim(stop+width);
    if(!*body||!*question){free(*body);free(*question);*body=*question=NULL;return false;}
    return true;
}
bool passage_question(const char *input){
    const char *const heads[]={"what ","who ","whom ","whose ","where ","when ","why ","which ","how ","did ","does ","do ","is ","are ","was ","were ","has ","have ","had ","can ","could ","would ","will ","should ","for how long ","in what year ","in which year ","on what day ","on which day ","at what time ","and what ","and who ","and where ","and when ","and why ","to whom ","to who ","from whom ","from where ","by whom ","with what ","with which ","question:"};
    for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(input,heads[i]))return true;
    const char *const wrappers[]={"according to the story,","according to the passage,","according to the text,","according to the article,","according to the document,","based on the passage,","in the passage,","in the story,","can you tell me ","could you tell me ","please tell me "};
    for(size_t i=0;i<sizeof wrappers/sizeof *wrappers;i++)if(at(input,wrappers[i])){
        const char *q=input+strlen(wrappers[i]);
        if(chat_ascii_word_match(q,"what")||chat_ascii_word_match(q,"who")||chat_ascii_word_match(q,"where")||chat_ascii_word_match(q,"when")||chat_ascii_word_match(q,"why")||chat_ascii_word_match(q,"which")||chat_ascii_word_match(q,"how"))return true;
    }
    const char *const fragments[]={"why","where","when","how"};
    for(size_t i=0;i<sizeof fragments/sizeof *fragments;i++)if(chat_equal(input,fragments[i]))return true;
    size_t n=strlen(input);return n&& (input[n-1]=='?'||(n>=3&&!strcmp(input+n-3,"？")));
}
/* Reference control is recognised only at the outer request boundary.
 * Everything after a registration header is literal user material. */
ReferenceRequest reference_parse(const char *input){
    static const struct {const char *head;ReferenceKind kind;bool en,payload;} rules[]={
        {"Reference text:",REF_SET,true,true},{"Reference:",REF_SET,true,true},
        {"参照資料：",REF_SET,false,true},{"参照資料:",REF_SET,false,true},
        {"According to the reference,",REF_ASK,true,true},{"Question about the reference:",REF_ASK,true,true},
        {"参照資料によると、",REF_ASK,false,true},{"参照資料への質問：",REF_ASK,false,true},
        {"参照資料への質問:",REF_ASK,false,true},
        {"Find in the reference:",REF_FIND,true,true},{"参照資料内を検索：",REF_FIND,false,true},{"参照資料内を検索:",REF_FIND,false,true},
        {"Show the reference",REF_SHOW,true,false},{"Show me the reference",REF_SHOW,true,false},{"参照資料を表示して",REF_SHOW,false,false},
        {"Clear the reference",REF_CLEAR,true,false},{"参照資料を破棄して",REF_CLEAR,false,false},
        {"Summarize the reference",REF_SUMMARY,true,false},{"参照資料を要約して",REF_SUMMARY,false,false},
        {"Turn the reference into bullet points",REF_BULLETS,true,false},{"参照資料を箇条書きにして",REF_BULLETS,false,false},
        {"Turn the reference into a table",REF_TABLE,true,false},{"参照資料を表にして",REF_TABLE,false,false}
    };
    while(isspace((unsigned char)*input))input++;
    if(at(input,"please "))input+=7;
    for(size_t i=0;i<sizeof(rules)/sizeof(*rules);i++)if(at(input,rules[i].head)){
        const char *payload=input+strlen(rules[i].head);
        if(rules[i].payload)return (ReferenceRequest){rules[i].kind,payload,rules[i].en};
        while(isspace((unsigned char)*payload))payload++;
        if(*payload=='.'||*payload=='?'||*payload=='!')payload++;
        else if(at(payload,"。")||at(payload,"？")||at(payload,"！"))payload+=3;
        while(isspace((unsigned char)*payload))payload++;
        if(!*payload)return (ReferenceRequest){rules[i].kind,NULL,rules[i].en};
    }
    return (ReferenceRequest){0};
}
void reference_free(ReferenceDoc *d){
    if(!d)return;
    free(d->text);passage_free(&d->passage);sem_focus_free(&d->focus);*d=(ReferenceDoc){0};
}
bool reference_build(const Knowledge *k,const char *text,ReferenceDoc *d){
    *d=(ReferenceDoc){0};
    d->text=chat_trim(text);if(!d->text)return false;
    if(!*d->text){reference_free(d);return true;}
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));
    if(!parts){reference_free(d);return false;}
    size_t n=lang_sentences(d->text,parts,CHAT_DOCUMENT_SEGMENTS);
    d->passage.handled=true;
    if(!n)d->passage.skipped=1;
    for(size_t i=0;i<n;i++){
        if(strlen(parts[i])<=CHAT_TEXT_MAX&&passage_fact(k,&d->passage.facts,parts[i]))d->passage.parsed++;
        else d->passage.skipped++;
        free(parts[i]);
    }
    free(parts);return true;
}
bool reference_find(const ReferenceDoc *d,const char *phrase,char **result){
    *result=NULL;
    if(!d->text||!*phrase)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(d->text,parts,CHAT_DOCUMENT_SEGMENTS);
    ChatBuf b={0};
    for(size_t i=0;i<n;i++){
        if(chat_contains(parts[i],phrase)){
            if(b.n)cb_add(&b,"\n");
            cb_add(&b,parts[i]);
        }
        free(parts[i]);
    }
    free(parts);
    if(b.failed||b.n>CHAT_DOCUMENT_MAX){bool ok=!b.failed;free(b.s);return ok;}
    if(b.n){*result=cb_take(&b);return *result!=NULL;}
    free(b.s);return true;
}
