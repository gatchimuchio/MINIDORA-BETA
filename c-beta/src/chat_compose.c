/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Rhetorical roles are separate from surface grammar. Payload is supplied
 * by the speaker, not generated as alleged facts about the world. */
typedef enum { D_TO, D_PURPOSE, D_REASON, D_REQUEST, D_RESULT, D_NEXT, D_DEADLINE, D_CONTEXT, D_SUBJECT, D_CLAIM, D_EVIDENCE, D_CONDITION, D_SCOPE, D_COUNTER, D_LIMIT, D_CONCLUSION, D_N } DraftRole;
typedef enum { D_EMAIL, D_REPORT, D_PROSE, D_ARGUMENT } DraftKind;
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
    {"Recipient:",D_TO},{"Next steps:",D_NEXT},{"Requested deadline:",D_DEADLINE},
    {"The central claim is:",D_CLAIM},{"The supporting grounds are:",D_EVIDENCE},{"The stated condition is:",D_CONDITION},
    {"The defined scope is:",D_SCOPE},{"The counterargument is:",D_COUNTER},{"The stated limitation is:",D_LIMIT},{"The stated conclusion is:",D_CONCLUSION},
    {"主張するのは、",D_CLAIM},{"その根拠として示すのは、",D_EVIDENCE},{"適用条件は、",D_CONDITION},{"適用範囲は、",D_SCOPE},
    {"一方、考慮すべき反論は、",D_COUNTER},{"ただし、制約として、",D_LIMIT},{"示された結論は、",D_CONCLUSION},
    {"今後の対応：",D_NEXT},{"希望期限：",D_DEADLINE},{"依頼事項：",D_REQUEST},{"ご連絡の目的：",D_PURPOSE},
    {"The reason for this message is:",D_REASON},{"I am writing about the following:",D_PURPOSE},
    {"Subject:",D_SUBJECT},{"件名:",D_SUBJECT},{"件名：",D_SUBJECT},{"件名は",D_SUBJECT},
    {"Claim:",D_CLAIM},{"Claim is ",D_CLAIM},{"The claim is ",D_CLAIM},{"主張:",D_CLAIM},{"主張：",D_CLAIM},{"主張は",D_CLAIM},
    {"Evidence:",D_EVIDENCE},{"Grounds:",D_EVIDENCE},{"根拠:",D_EVIDENCE},{"根拠：",D_EVIDENCE},{"根拠は",D_EVIDENCE},
    {"Condition:",D_CONDITION},{"Scope:",D_SCOPE},{"条件:",D_CONDITION},{"条件：",D_CONDITION},{"条件は",D_CONDITION},{"適用範囲は",D_SCOPE},{"適用範囲：",D_SCOPE},{"適用範囲:",D_SCOPE},
    {"Counterargument:",D_COUNTER},{"Objection:",D_COUNTER},{"反論:",D_COUNTER},{"反論：",D_COUNTER},{"反論は",D_COUNTER},
    {"Limitation:",D_LIMIT},{"Caveat:",D_LIMIT},{"制約:",D_LIMIT},{"制約：",D_LIMIT},{"制約は",D_LIMIT},{"限界は",D_LIMIT},
    {"Conclusion:",D_CONCLUSION},{"結論:",D_CONCLUSION},{"結論：",D_CONCLUSION},{"結論は",D_CONCLUSION},
    {"経緯は",D_CONTEXT},{"経緯:",D_CONTEXT},{"経緯：",D_CONTEXT},{"Context:",D_CONTEXT}
};
static bool starts(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
bool discourse_anchor(const char *s){
    for(size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);i++)if(starts(s,prefixes[i].prefix))return true;
    return false;
}
static char *sentence_content(const char *s){
    char *t=chat_trim(s);if(!t)return NULL;
    size_t n=strlen(t);while(n&&(t[n-1]=='.'||t[n-1]==';'))t[--n]=0;
    if(n>=3&&(!strcmp(t+n-3,"。")||!strcmp(t+n-3,"；")))t[n-3]=0;
    return t;
}
static bool set_role(Draft *d,DraftRole role,const char *s){
    char *clean=sentence_content(s);if(!clean)return false;
    if(!*clean){free(clean);return true;}
    if(d->slots[role]){ChatBuf b={0};cb_fmt(&b,"%s%s%s",d->slots[role],d->en?"; ":"、",clean);free(clean);clean=cb_take(&b);if(!clean)return false;free(d->slots[role]);}
    d->slots[role]=clean;return true;
}
static bool parse_payload(Draft *d,const char *payload,bool *valid){
    char *parts[64]={0};size_t n=lang_notes(payload,parts,64);*valid=n>0&&n<64;bool ok=true;
    for(size_t j=0;j<n;j++){
        char *s=parts[j];bool found=false;
        if(ok&&*valid){
            for(size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);i++)if(starts(s,prefixes[i].prefix)){
                ok=set_role(d,prefixes[i].role,s+strlen(prefixes[i].prefix));found=true;break;
            }
            if(!found&&*s){
                if(d->content.n)cb_add(&d->content,d->en?" ":"");
                cb_add(&d->content,s);
                size_t z=strlen(s);
                if(s[z-1]!='.'&&s[z-1]!='!'&&s[z-1]!='?'&&s[z-1]!=';'&&(z<3||
                   (strcmp(s+z-3,"。")&&strcmp(s+z-3,"！")&&strcmp(s+z-3,"？")&&strcmp(s+z-3,"；"))))
                    cb_add(&d->content,d->en?".":"。");
                ok=!d->content.failed;
            }
        }
        free(s);
    }
    return ok;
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
    const char *v=d->slots[r];size_t n=strlen(v);
    bool punct=n&&(v[n-1]=='.'||v[n-1]=='?'||v[n-1]=='!'||(n>=3&&(!strcmp(v+n-3,"。")||!strcmp(v+n-3,"？")||!strcmp(v+n-3,"！"))));
    return cb_fmt(b,"%s%s%s\n",d->en?en:ja,v,punct?"":d->en?".":"。");
}
/* The same source-role plan can be realized in different document genres.
 * Roles are emitted only when explicitly supplied. */
static void emit_argument(ChatBuf *b,const Draft *d,bool prose){
    emit(b,d,D_CLAIM,prose?"主張するのは、":"主張：",prose?"The central claim is: ":"Claim: ");
    emit(b,d,D_EVIDENCE,prose?"その根拠として示すのは、":"根拠：",prose?"The supporting grounds are: ":"Evidence: ");
    emit(b,d,D_CONDITION,prose?"適用条件は、":"条件：",prose?"The stated condition is: ":"Condition: ");
    emit(b,d,D_SCOPE,prose?"適用範囲は、":"適用範囲：",prose?"The defined scope is: ":"Scope: ");
    emit(b,d,D_COUNTER,prose?"一方、考慮すべき反論は、":"反論：",prose?"The counterargument is: ":"Counterargument: ");
    emit(b,d,D_LIMIT,prose?"ただし、制約として、":"制約：",prose?"The stated limitation is: ":"Limitation: ");
    emit(b,d,D_CONCLUSION,prose?"示された結論は、":"結論：",prose?"The stated conclusion is: ":"Conclusion: ");
}
static void draft_render(ChatBuf *b,const Draft *d,DraftKind kind){
    if(kind==D_EMAIL){
        if(d->slots[D_SUBJECT])cb_fmt(b,d->en?"Subject: %s\n\n":"件名：%s\n\n",d->slots[D_SUBJECT]);
        if(d->en){if(d->slots[D_TO])cb_fmt(b,"Dear %s,\n\n",d->slots[D_TO]);else cb_add(b,"Hello,\n\n");}
        else{if(d->slots[D_TO])cb_fmt(b,"%s%s\n\n",d->slots[D_TO],(chat_contains(d->slots[D_TO],"様")||chat_contains(d->slots[D_TO],"さん")||chat_contains(d->slots[D_TO],"先生")||chat_contains(d->slots[D_TO],"御中"))?"":"様");cb_add(b,"お世話になっております。\n\n");}
        emit(b,d,D_PURPOSE,"ご連絡の目的：","I am writing about the following: ");
        emit(b,d,D_CONTEXT,"経緯：","Context: ");
        emit(b,d,D_REASON,"理由：","The reason for this message is: ");
        emit(b,d,D_RESULT,"結果：","Result: ");
        if(d->content.n)cb_fmt(b,"%s\n",d->content.s);
        emit_argument(b,d,false);
        if(d->slots[D_REQUEST]&&d->en)cb_fmt(b,"Could you %s?\n",d->slots[D_REQUEST]);
        else emit(b,d,D_REQUEST,"お願いしたいことは、","Request: ");
        emit(b,d,D_DEADLINE,"希望期限：","Requested deadline: ");
        emit(b,d,D_NEXT,"今後の対応：","Next steps: ");
        cb_add(b,d->en?"\nThank you for your consideration.\n\nBest regards,":"\nよろしくお願いいたします。");
    }else{
        emit(b,d,D_TO,"宛先：","Recipient: ");
        emit(b,d,D_SUBJECT,"件名：","Subject: ");
        emit(b,d,D_PURPOSE,"目的：","Purpose: ");
        emit(b,d,D_CONTEXT,"経緯：","Context: ");
        if(d->content.n)cb_fmt(b,"%s\n",d->content.s);
        emit(b,d,D_REASON,"理由：","Reason: ");
        emit(b,d,D_RESULT,"結果：","Result: ");
        emit_argument(b,d,kind==D_ARGUMENT||kind==D_PROSE);
        emit(b,d,D_REQUEST,"依頼事項：","Request: ");
        emit(b,d,D_NEXT,"今後の対応：","Next steps: ");
        emit(b,d,D_DEADLINE,"期限：","Deadline: ");
    }
}
static bool set_span(Draft *d,DraftRole r,const char *p,const char *end){
    char *s=chat_slice(p,end?(size_t)(end-p):strlen(p));if(!s)return false;
    bool ok=set_role(d,r,s);free(s);return ok;
}
/* Standard dative/request complements: the recipient and requested
 * action remain distinct even when the action uses unfamiliar vocabulary. */
static bool email_complement(Draft *d,const char *input){
    const char *email=strstr(input," email");if(!email)email=strstr(input," Email");
    if(!email)return true;
    const char *asking=strstr(email," asking ");if(!asking)return true;
    const char *recipient=NULL,*end=NULL,*action=NULL;
    if(starts(email+6," to ")){
        recipient=email+10;end=asking;
        const char *const forms[]={" asking them to "," asking him to "," asking her to "," asking you to "};
        for(size_t i=0;i<sizeof(forms)/sizeof(*forms);i++)if(starts(asking,forms[i])){action=asking+strlen(forms[i]);break;}
        if(!action)return true;
    }else{
        recipient=asking+8;end=strstr(recipient," to ");if(end)action=end+4;
    }
    if(!action||!recipient||!end||end<=recipient)return true;
    /* Reason is split only when supplied outside quotations. Retain
       all timing modifiers in the request itself. */
    const char *reason=(strpbrk(action,"\"")||chat_contains(action,"「"))?NULL:strstr(action," because ");
    if(!set_span(d,D_TO,recipient,end)||!set_span(d,D_REQUEST,action,reason))return false;
    if(reason&&!set_role(d,D_REASON,reason+9))return false;
    return true;
}
bool compose_text(const Knowledge *k,const char *input,const char *previous,bool *handled,Evidence *e){
    (void)k;*handled=false;
    Draft d={0};d.en=chat_is_english(input);
    const char *const mail[]={"メールを書いて","メールを作って","メールにして","メール文を作","依頼文を書いて","write an email","draft an email","Write an email","Draft an email"};
    const char *const report[]={"報告文にして","報告書を書いて","報告書にして","報告文を書いて","write a report","Write a report","draft a report","Draft a report"};
    const char *const prose[]={"文章にして","文面にして","文章を書いて","文章を整えて","rewrite the following","Rewrite the following","turn this into prose","Turn this into prose"};
    const char *const argument[]={"論説文を書いて","論説文にして","論旨を文章にして","write an argument","Write an argument","write an opinion piece","Write an opinion piece"};
    const char *payload=payload_start(input);size_t head=payload?(size_t)(payload-input):strlen(input);
    char *command=chat_slice(input,head);if(!command)return false;
    const char *const *groups[]={mail,report,argument,prose};size_t sizes[]={sizeof(mail)/sizeof(*mail),sizeof(report)/sizeof(*report),sizeof(argument)/sizeof(*argument),sizeof(prose)/sizeof(*prose)};
    const DraftKind kinds[]={D_EMAIL,D_REPORT,D_ARGUMENT,D_PROSE};
    for(size_t j=0;j<4&&!*handled;j++)for(size_t i=0;i<sizes[j];i++)if(chat_contains(command,groups[j][i])){d.kind=kinds[j];*handled=true;break;}
    bool both=false;
    const char *const dual[]={"write both an email and a report","Write both an email and a report","write an email and a report","Write an email and a report","メールと報告書を作って","報告書とメールを作って","メールと報告書を書いて"};
    for(size_t i=0;i<sizeof(dual)/sizeof(*dual);i++)if(chat_contains(command,dual[i])){both=true;*handled=true;d.kind=D_EMAIL;break;}
    if(*handled&&d.kind!=D_EMAIL&&(chat_contains(command,"表形式")||chat_contains(command,"表にして")||chat_contains(command,"表に整理して")||
        chat_contains(command,"as a table")||chat_contains(command,"into a table")||chat_contains(command,"in a table")||chat_contains(command,"table format")||
        chat_contains(command,"箇条書き")||chat_contains(command,"bullet points")||chat_contains(command,"bullet list")||chat_contains(command,"bulleted list"))) *handled=false;
    if(*handled&&d.kind==D_REPORT&&!payload&&(chat_contains(command," about ")||chat_contains(command," on ")||chat_contains(command,"について")||chat_contains(command,"に関する"))) *handled=false;
    free(command);if(!*handled)return true;
    if(!payload&&(chat_contains(input,"先ほどの")||chat_contains(input,"直前の")||chat_contains(input,"previous answer")))payload=previous;
    if(!payload&&d.en&&d.kind==D_EMAIL&&!email_complement(&d,input)){draft_free(&d);return false;}
    bool valid=true;
    if(payload&&!parse_payload(&d,payload,&valid)){draft_free(&d);return false;}
    if(!valid){draft_free(&d);return true;}
    bool substance=d.content.n!=0;for(size_t i=1;i<D_N;i++)substance|=d.slots[i]!=NULL;
    if(!substance){draft_free(&d);return true;}
    ChatBuf b={0};
    if(both){
        cb_add(&b,d.en?"## Email\n\n":"## メール\n\n");draft_render(&b,&d,D_EMAIL);
        cb_add(&b,d.en?"\n\n## Report\n\n":"\n\n## 報告書\n\n");draft_render(&b,&d,D_REPORT);
    }else draft_render(&b,&d,d.kind);
    char *result=cb_take(&b);bool ok=result&&evidence_add(e,result,"利用者指定内容から構成した下書き",input,"discourse-v2");
    free(result);draft_free(&d);return ok;
}
