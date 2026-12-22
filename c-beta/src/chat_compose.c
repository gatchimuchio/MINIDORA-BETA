/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Rhetorical roles are separate from surface grammar. Payload is supplied
 * by the speaker, not generated as alleged facts about the world. */
typedef enum { D_TO, D_PURPOSE, D_REASON, D_REQUEST, D_RESULT, D_NEXT, D_DEADLINE, D_CONTEXT, D_N } DraftRole;
typedef enum { D_EMAIL, D_REPORT, D_PROSE } DraftKind;
typedef struct {DraftKind kind;bool en;char *slots[D_N];ChatBuf content;} Draft;
static void draft_free(Draft *d){for(size_t i=0;i<D_N;i++)free(d->slots[i]);free(d->content.s);}
typedef struct {const char *prefix;DraftRole role;} RolePrefix;
static const RolePrefix prefixes[]={
    {"宛先は",D_TO},{"宛先:",D_TO},{"宛先：",D_TO},{"To:",D_TO},{"目的は",D_PURPOSE},{"目的:",D_PURPOSE},{"目的：",D_PURPOSE},{"Purpose:",D_PURPOSE},
    {"理由は",D_REASON},{"理由:",D_REASON},{"理由：",D_REASON},{"Reason:",D_REASON},
    {"お願いは",D_REQUEST},{"依頼は",D_REQUEST},{"希望は",D_REQUEST},{"依頼:",D_REQUEST},{"依頼：",D_REQUEST},{"Request:",D_REQUEST},
    {"結果は",D_RESULT},{"結果:",D_RESULT},{"結果：",D_RESULT},{"Result:",D_RESULT},
    {"次の対応は",D_NEXT},{"対応:",D_NEXT},{"対応：",D_NEXT},{"Next:",D_NEXT},
    {"締切は",D_DEADLINE},{"期限は",D_DEADLINE},{"期限:",D_DEADLINE},{"期限：",D_DEADLINE},{"Deadline:",D_DEADLINE},
    {"The purpose is ",D_PURPOSE},{"The reason is ",D_REASON},
    {"The result is ",D_RESULT},{"The deadline is ",D_DEADLINE},

    {"背景は",D_CONTEXT},{"次に行うのは",D_NEXT},{"次の作業は",D_NEXT},
    {"経緯は",D_CONTEXT},{"経緯:",D_CONTEXT},{"経緯：",D_CONTEXT},{"Context:",D_CONTEXT}
};
static bool starts(const char *s,const char *p){return strlen(s)>=strlen(p)&&!strncmp(s,p,strlen(p));}
static char *sentence_content(const char *s){
    char *t=chat_trim(s);if(!t)return NULL;
    size_t n=strlen(t);while(n&&(t[n-1]=='.'||t[n-1]==';'))t[--n]=0;
    if(n>=3&&!strcmp(t+n-3,"。"))t[n-3]=0;
    return t;
}
static bool set_role(Draft *d,DraftRole role,const char *s){
    char *clean=sentence_content(s);if(!clean)return false;
    if(!*clean){free(clean);return true;}
    if(d->slots[role]){ChatBuf b={0};cb_fmt(&b,"%s%s%s",d->slots[role],d->en?"; ":"、",clean);free(clean);clean=cb_take(&b);if(!clean)return false;free(d->slots[role]);}
    d->slots[role]=clean;return true;
}
static bool parse_payload(Draft *d,const char *payload){
    const char *p=payload;
    while(*p){
        const char *end=p;
        /* Line and Japanese sentence boundaries retain labels in clauses.
         * English full stops split only when followed by whitespace. */
        while(*end&&*end!='\n'&&*end!=';'&&strncmp(end,"。",3)&&!(*end=='.'&&(end[1]==' '||end[1]==0)))end++;
        char *raw=chat_slice(p,(size_t)(end-p)),*s=raw?chat_trim(raw):NULL;free(raw);if(!s)return false;
        bool found=false,ok=true;
        for(size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);i++)if(starts(s,prefixes[i].prefix)){
            ok=set_role(d,prefixes[i].role,s+strlen(prefixes[i].prefix));found=true;break;}
        if(!found&&*s){if(d->content.n)cb_add(&d->content,d->en?" ":"");cb_add(&d->content,s);cb_add(&d->content,d->en?".":"。");}
        free(s);if(!ok||d->content.failed)return false;
        p=*end?end+(!strncmp(end,"。",3)?3:1):end;
    }
    return true;
}
static const char *payload_start(const char *s){
    const char *colon=strchr(s,':'),*ja=strstr(s,"：");
    if(ja&&(!colon||ja<colon))return ja+3;
    if(colon)return colon+1;
    const char *period=strstr(s,"。");if(period)return period+3;
    const char *line=strchr(s,'\n');return line?line+1:NULL;
}
static bool emit(ChatBuf *b,const Draft *d,DraftRole r,const char *ja,const char *en){
    if(!d->slots[r])return true;
    return cb_fmt(b,"%s%s%s\n",d->en?en:ja,d->slots[r],d->en?".":"。");
}
bool compose_text(const Knowledge *k,const char *input,const char *previous,bool *handled,Evidence *e){
    (void)k;*handled=false;
    Draft d={0};d.en=chat_is_english(input);
    const char *const mail[]={"メールを書いて","メールを作って","メールにして","メール文を作","依頼文を書いて","write an email","draft an email","Write an email","Draft an email"};
    const char *const report[]={"報告文にして","報告書を書いて","報告書にして","報告文を書いて","write a report","Write a report","draft a report","Draft a report"};
    const char *const prose[]={"文章にして","文面にして","文章を書いて","文章を整えて","rewrite the following","Rewrite the following","turn this into prose","Turn this into prose"};
    const char *payload=payload_start(input);size_t head=payload?(size_t)(payload-input):strlen(input);
    char *command=chat_slice(input,head);if(!command)return false;
    const char *const *groups[]={mail,report,prose};size_t sizes[]={sizeof(mail)/sizeof(*mail),sizeof(report)/sizeof(*report),sizeof(prose)/sizeof(*prose)};
    for(size_t j=0;j<3&&!*handled;j++)for(size_t i=0;i<sizes[j];i++)if(chat_contains(command,groups[j][i])){d.kind=(DraftKind)j;*handled=true;break;}
    if(*handled&&d.kind!=D_EMAIL&&(chat_contains(command,"表形式")||chat_contains(command,"表にして")||chat_contains(command,"表に整理して")||
        chat_contains(command,"as a table")||chat_contains(command,"into a table")||chat_contains(command,"in a table")||chat_contains(command,"table format")||
        chat_contains(command,"箇条書き")||chat_contains(command,"bullet points")||chat_contains(command,"bullet list")||chat_contains(command,"bulleted list"))) *handled=false;
    if(*handled&&d.kind==D_REPORT&&!payload&&(chat_contains(command," about ")||chat_contains(command," on ")||chat_contains(command,"について")||chat_contains(command,"に関する"))) *handled=false;
    free(command);if(!*handled)return true;
    if(!payload&&(chat_contains(input,"先ほどの")||chat_contains(input,"直前の")||chat_contains(input,"previous answer")))payload=previous;
    /* English request complement is a rhetorical request, not a fact. */
    if(!payload&&d.en&&d.kind==D_EMAIL){
        const char *asking=strstr(input," asking ");
        if(asking){asking+=8;const char *to=strstr(asking," to ");if(to){char *name=chat_slice(asking,(size_t)(to-asking));if(!name)return false;
            bool ok=set_role(&d,D_TO,name)&&set_role(&d,D_REQUEST,to+4);free(name);if(!ok){draft_free(&d);return false;}}}
    }
    if(payload&&!parse_payload(&d,payload)){draft_free(&d);return false;}
    bool substance=d.content.n!=0;for(size_t i=1;i<D_N;i++)substance|=d.slots[i]!=NULL;
    if(!substance){draft_free(&d);return true;}
    ChatBuf b={0};
    if(d.kind==D_EMAIL){
        if(d.en){if(d.slots[D_TO])cb_fmt(&b,"Dear %s,\n\n",d.slots[D_TO]);else cb_add(&b,"Hello,\n\n");}
        else{if(d.slots[D_TO])cb_fmt(&b,"%s%s\n\n",d.slots[D_TO],chat_contains(d.slots[D_TO],"様")?"":"様");cb_add(&b,"お世話になっております。\n\n");}
        emit(&b,&d,D_PURPOSE,"ご連絡の目的：","I am writing regarding ");
        emit(&b,&d,D_CONTEXT,"経緯：","Context: ");
        emit(&b,&d,D_REASON,"理由：","The reason is ");
        emit(&b,&d,D_RESULT,"結果：","Result: ");
        if(d.content.n)cb_fmt(&b,"%s\n",d.content.s);
        if(d.slots[D_REQUEST]&&d.en)cb_fmt(&b,"Could you %s?\n",d.slots[D_REQUEST]);
        else emit(&b,&d,D_REQUEST,"お願いしたいことは、","Request: ");
        emit(&b,&d,D_DEADLINE,"希望期限：","Requested deadline: ");
        emit(&b,&d,D_NEXT,"今後の対応：","Next steps: ");
        cb_add(&b,d.en?"\nThank you for your consideration.\n\nBest regards,":"\nよろしくお願いいたします。");
    }else{
        emit(&b,&d,D_PURPOSE,"目的：","Purpose: ");
        emit(&b,&d,D_CONTEXT,"経緯：","Context: ");
        if(d.content.n)cb_fmt(&b,"%s\n",d.content.s);
        emit(&b,&d,D_REASON,"理由：","Reason: ");
        emit(&b,&d,D_RESULT,"結果：","Result: ");
        emit(&b,&d,D_REQUEST,"依頼事項：","Request: ");
        emit(&b,&d,D_NEXT,"今後の対応：","Next steps: ");
        emit(&b,&d,D_DEADLINE,"期限：","Deadline: ");
    }
    char *result=cb_take(&b);bool ok=result&&evidence_add(e,result,"利用者指定内容から構成した下書き",input,"discourse-v1");
    free(result);draft_free(&d);return ok;
}
