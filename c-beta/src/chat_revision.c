/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

#define REVISION_LIMIT 8
#define DOCUMENT_LIMIT CHAT_DOCUMENT_MAX

typedef struct {const char *start;bool previous;} RevisionHead;
static const RevisionHead heads[]={
    {"revise the draft:",false},{"edit the draft:",false},{"revise the document:",false},
    {"in the draft,",false},{"in the document,",false},
    {"revise the previous answer:",true},{"edit the previous answer:",true},{"in the previous answer,",true},
    {"前の下書きを修正して：",false},{"前の下書きを修正して:",false},{"前の文書を修正して：",false},{"前の文書を修正して:",false},
    {"下書きを修正して：",false},{"下書きを修正して:",false},{"前の下書きの",false},{"前の文書の",false},
    {"直前の回答を修正して：",true},{"直前の回答を修正して:",true},{"直前の回答の",true}
};
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static const char *spaces(const char *p){while(*p&&isspace((unsigned char)*p))p++;return p;}
static const char *head(const char *s,bool *previous){
    s=spaces(s);if(at(s,"please "))s=spaces(s+7);
    for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(s,heads[i].start)){
        const char *p=spaces(s+strlen(heads[i].start));size_t n=strlen(heads[i].start);
        /* A possessive document reference alone is not an edit command. */
        if(n>=3&&!strcmp(heads[i].start+n-3,"の")&&!(at(p,"「")||at(p,"『")||at(p,"\"")||at(p,"“")))continue;
        *previous=heads[i].previous;return p;
    }
    return NULL;
}
typedef enum {V_VIEW,V_BULLETS,V_TABLE,V_SUMMARY} ViewKind;
typedef struct {const char *command;bool previous;ViewKind kind;} ViewRequest;
static const ViewRequest views[]={
    {"show the previous answer",true,V_VIEW},{"show your last answer",true,V_VIEW},{"show me the previous answer",true,V_VIEW},{"直前の回答を表示して",true,V_VIEW},{"直前の回答を見せて",true,V_VIEW},
    {"show me the draft",false,V_VIEW},{"show the draft",false,V_VIEW},{"前の下書きを見せて",false,V_VIEW},{"下書きを表示して",false,V_VIEW},
    {"turn the draft into bullet points",false,V_BULLETS},{"format the draft as bullet points",false,V_BULLETS},
    {"turn the previous answer into bullet points",true,V_BULLETS},{"format the previous answer as bullet points",true,V_BULLETS},
    {"前の下書きを箇条書きにして",false,V_BULLETS},{"前の文書を箇条書きにして",false,V_BULLETS},{"直前の回答を箇条書きにして",true,V_BULLETS},
    {"turn the draft into a table",false,V_TABLE},{"format the draft as a table",false,V_TABLE},{"format the previous answer as a table",true,V_TABLE},
    {"前の下書きを表にして",false,V_TABLE},{"前の文書を表にして",false,V_TABLE},{"直前の回答を表にして",true,V_TABLE},
    {"summarize the draft",false,V_SUMMARY},{"summarize the previous answer",true,V_SUMMARY},{"前の下書きを要約して",false,V_SUMMARY},{"前の文書を要約して",false,V_SUMMARY},{"直前の回答を要約して",true,V_SUMMARY}
};
static const ViewRequest *view_request(const char *input){
    const char *p=spaces(input);if(at(p,"please "))p=spaces(p+7);
    for(size_t i=0;i<sizeof(views)/sizeof(*views);i++)if(at(p,views[i].command)){
        const char *end=spaces(p+strlen(views[i].command));
        if(at(end,"。")||at(end,"？"))end=spaces(end+3);else if(*end=='.'||*end=='!'||*end=='?')end=spaces(end+1);
        if(!*end)return &views[i];
    }
    return NULL;
}
RevisionScope revision_scope(const char *input,bool *previous){
    *previous=false;if(head(input,previous))return REV_LITERAL;
    const ViewRequest *view=view_request(input);if(!view)return REV_NONE;
    *previous=view->previous;return view->kind==V_VIEW?REV_SHOW:REV_TRANSFORM;
}
bool revision_recognize(const char *input){bool previous=false;return revision_scope(input,&previous)!=REV_NONE;}
static bool take(const char **s,const char *token){
    const char *p=spaces(*s);if(!at(p,token))return false;*s=spaces(p+strlen(token));return true;
}
/* Quoted spans, not their contents, participate in the command grammar. */
static char *quoted(const char **s){
    const char *p=spaces(*s),*close=NULL;size_t n=0;
    const char *const opens[]={"\"","“","「","『"},*const closes[]={"\"","”","」","』"};
    for(size_t i=0;i<4;i++)if(at(p,opens[i])){n=strlen(opens[i]);close=closes[i];break;}
    if(!close)return NULL;
    p+=n;const char *z=strstr(p,close);
    if(!z||z==p)return NULL;
    char *v=chat_slice(p,(size_t)(z-p));if(v)*s=spaces(z+strlen(close));return v;
}
typedef enum { V_REPLACE,V_REMOVE,V_APPEND,V_PREPEND } RevisionKind;
typedef struct {RevisionKind kind;bool all;char *from,*to;} Edit;
static void edit_free(Edit *e){free(e->from);free(e->to);*e=(Edit){0};}
static bool edit_parse(const char **s,Edit *e){
    const char *p=spaces(*s);*e=(Edit){0};
    if(take(&p,"replace all ")){e->kind=V_REPLACE;e->all=true;}
    else if(take(&p,"replace "))e->kind=V_REPLACE;
    else if(take(&p,"remove all ")||take(&p,"delete all ")){e->kind=V_REMOVE;e->all=true;}
    else if(take(&p,"remove ")||take(&p,"delete "))e->kind=V_REMOVE;
    else if(take(&p,"append ")){e->kind=V_APPEND;e->to=quoted(&p);goto done;}
    else if(take(&p,"prepend ")){e->kind=V_PREPEND;e->to=quoted(&p);goto done;}
    else if(take(&p,"末尾に")){e->kind=V_APPEND;e->to=quoted(&p);if(!e->to||!(take(&p,"を追加して")||take(&p,"を追加")))return false;goto done;}
    else if(take(&p,"冒頭に")){e->kind=V_PREPEND;e->to=quoted(&p);if(!e->to||!(take(&p,"を追加して")||take(&p,"を追加")))return false;goto done;}
    else {
        e->from=quoted(&p);if(!e->from)return false;
        if(take(&p,"をすべて"))e->all=true;else if(!take(&p,"を"))return false;
        if(take(&p,"削除して")||take(&p,"削除")){e->kind=V_REMOVE;goto done;}
        e->kind=V_REPLACE;e->to=quoted(&p);
        if(!e->to||(!take(&p,"に置換して")&&!take(&p,"に置換")&&!take(&p,"に変更して")&&!take(&p,"に変更")&&!take(&p,"に変えて")))return false;
        goto done;
    }
    e->from=quoted(&p);if(!e->from)return false;
    if(e->kind==V_REPLACE){if(!take(&p,"with "))return false;e->to=quoted(&p);}
done:
    if((e->kind==V_REPLACE&&(!e->from||!e->to))||(e->kind==V_REMOVE&&!e->from)||
       ((e->kind==V_APPEND||e->kind==V_PREPEND)&&!e->to))return false;
    *s=p;return true;
}
static const char *delimiter(const char *p){
    p=spaces(p);const char *const sep[]={";","；","。",".","、"," and then ","and then "};
    for(size_t i=0;i<sizeof(sep)/sizeof(*sep);i++)if(at(p,sep[i]))return spaces(p+strlen(sep[i]));
    return NULL;
}
static size_t occurrences(const char *s,const char *needle){
    size_t n=0,z=strlen(needle);const char *p=s;
    while((p=strstr(p,needle))){n++;p+=z;}
    return n;
}
/* Failure strings are stable classifications rendered at the response boundary. */
static bool apply(const Edit *e,char **doc,const char **failure){
    const char *s=*doc;ChatBuf b={0};size_t size=strlen(s);
    if(e->kind==V_APPEND||e->kind==V_PREPEND){
        if(size+strlen(e->to)+1>DOCUMENT_LIMIT){*failure="size";return true;}
        if(e->kind==V_APPEND){cb_add(&b,s);if(size&&s[size-1]!='\n')cb_add(&b,"\n");cb_add(&b,e->to);}
        else{cb_add(&b,e->to);if(e->to[strlen(e->to)-1]!='\n')cb_add(&b,"\n");cb_add(&b,s);}
    }else{
        size_t count=occurrences(s,e->from),from=strlen(e->from),to=e->to?strlen(e->to):0;
        if(!count){*failure="missing";return true;}
        if(count>1&&!e->all){*failure="ambiguous";return true;}
        if(to>from&&(to-from)>(DOCUMENT_LIMIT-size)/count){*failure="size";return true;}
        const char *p=s,*z=NULL;
        while((z=strstr(p,e->from))){
            cb_addn(&b,p,(size_t)(z-p));if(e->to)cb_add(&b,e->to);p=z+from;
        }
        cb_add(&b,p);
    }
    if(b.failed){free(b.s);return false;}
    char *result=cb_take(&b);if(!result)return false;
    char *trimmed=chat_trim(result);if(!trimmed){free(result);return false;}
    bool empty=!*trimmed;free(trimmed);
    if(empty||strlen(result)>DOCUMENT_LIMIT){free(result);*failure="size";return true;}
    free(*doc);*doc=result;return true;
}
bool revision_document(const char *input,const char *draft,const char *previous,bool *handled,const char **failure,char **result,const char **source){
    *result=NULL;*source=NULL;
    bool use_previous=false;const char *p=head(input,&use_previous);const ViewRequest *view=p?NULL:view_request(input);
    *handled=p!=NULL||view!=NULL;*failure=NULL;
    if(!*handled)return true;
    if(view)use_previous=view->previous;
    const char *base=use_previous?previous:draft;
    if(!base||!*base){*failure="no-document";return true;}
    *source=base;
    if(strlen(base)>DOCUMENT_LIMIT){*failure="size";return true;}
    if(view){
        if(view->kind==V_VIEW){*result=chat_dup(base);return *result!=NULL;}
        RequestPlan r={0};r.english=chat_is_english(base);r.source=(char*)base;
        r.kind=view->kind==V_SUMMARY?R_SOURCE_SUMMARY:R_SOURCE_REWRITE;
        r.layout=view->kind==V_TABLE?R_TABLE:view->kind==V_BULLETS?R_BULLETS:R_PARAGRAPHS;
        return request_document(&r,result);
    }
    char *candidate=chat_dup(base);if(!candidate)return false;
    bool ok=true;size_t n=0;
    while(*p&&!*failure){
        Edit edit={0};
        if(n==REVISION_LIMIT||!edit_parse(&p,&edit)){edit_free(&edit);*failure="syntax";break;}
        ok=apply(&edit,&candidate,failure);edit_free(&edit);n++;
        if(!ok||*failure||!*p)break;
        p=delimiter(p);if(!p){*failure="syntax";break;}
    }
    if(!n&&!*failure)*failure="syntax";
    if(ok&&!*failure){*result=candidate;candidate=NULL;}
    free(candidate);return ok;
}
