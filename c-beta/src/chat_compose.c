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
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_notes(payload,parts,CHAT_DOCUMENT_SEGMENTS);*valid=n>0;bool ok=true;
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
    free(parts);return ok;
}
static const char *payload_start(const char *s){
    const char *const separators[]={":","：","。","\n"};
    const char *first=NULL;size_t width=0;
    for(size_t i=0;i<sizeof(separators)/sizeof(*separators);i++){
        const char *at=strstr(s,separators[i]);
        if(at&&(!first||at<first)){first=at;width=strlen(separators[i]);}
    }
    return first?first+width:NULL;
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
/* Reuse the rhetorical role realization with a source owner supplied by
 * the common request plan, never parse its literal as a user command. */
bool compose_correspondence(const char *material,bool english,char **candidate){
    *candidate=NULL;Draft d={0};d.en=english;d.kind=D_EMAIL;bool valid=false;
    bool ok=parse_payload(&d,material,&valid);
    if(ok&&valid){ChatBuf b={0};draft_render(&b,&d,D_EMAIL);*candidate=cb_take(&b);ok=*candidate!=NULL;}
    draft_free(&d);return ok;
}
static bool writing_command(const char *s);
bool compose_candidate(const char *input,const char *previous,bool source_only,bool *handled,char **candidate,const char **source){
    *handled=false;*candidate=NULL;*source=NULL;
    Draft d={0};d.en=chat_is_english(input);
    const char *const mail[]={"メールを書いて","メールを作って","メールにして","メール文を作","依頼文を書いて","write an email","draft an email","Write an email","Draft an email"};
    const char *const report[]={"報告文にして","報告書を書いて","報告書にして","報告文を書いて","write a report","Write a report","draft a report","Draft a report"};
    const char *const prose[]={"文章にして","文面にして","文章を書いて","文章を整えて","rewrite the following","Rewrite the following","turn this into prose","Turn this into prose"};
    const char *const argument[]={"論説文を書いて","論説文にして","論旨を文章にして","write an argument","Write an argument","write an opinion piece","Write an opinion piece"};
    const char *payload=payload_start(input);size_t head=payload?(size_t)(payload-input):strlen(input);
    if(head>CHAT_TEXT_MAX||(source_only&&!payload))return true;
    char *command=chat_slice(input,head);if(!command)return false;
    if(source_only){
        /* Long source inputs require a bounded positive writing command.
           The delimiter belongs to the source boundary, not the control. */
        const char *end=command+strlen(command);
        size_t width=0;
        if(end>command&&(end[-1]==':'||end[-1]=='\n'))width=1;
        else if(end-command>=3&&(!memcmp(end-3,"：",3)||!memcmp(end-3,"。",3)))width=3;
        if(width)command[head-width]=0;
        if(!writing_command(command)){free(command);return true;}
        OutContract c={0};bool ok=contract_parse(command,&c);
        bool constrained=c.handled||c.unparsed_constraint;contract_free(&c);
        if(!ok){free(command);return false;}
        if(constrained){free(command);*handled=true;return true;}
    }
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
    *source=payload?payload:input;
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
    *candidate=cb_take(&b);draft_free(&d);return *candidate!=NULL;
}

/* An open document plan has user-defined section identities. A section is
 * not a genre or a fixed rhetorical role. Only explicitly associated source
 * spans may populate it. Commands in the source are inert text. */
#define SECTION_MAX 64u
#define SECTION_NAME_MAX 256u
typedef struct {char *name;ChatBuf body;} OpenSection;
static const char *line_end(const char *s){const char *end=strchr(s,'\n');return end?end:s+strlen(s);}
static const char *line_next(const char *end){return *end?end+1:end;}
static char *line_trim(const char *s,const char *end){
    char *raw=chat_slice(s,(size_t)(end-s));if(!raw)return NULL;
    char *out=chat_trim(raw);free(raw);return out;
}
static bool writing_command(const char *s){
    const char *const polite[]={"please ","could you ","can you ","would you "};
    for(size_t i=0;i<sizeof(polite)/sizeof(*polite);i++)if(starts(s,polite[i])){s+=strlen(polite[i]);break;}
    const char *const verbs[]={"write ","draft ","create ","prepare ","compose ","generate ","assemble "};
    for(size_t i=0;i<sizeof(verbs)/sizeof(*verbs);i++)if(starts(s,verbs[i]))return true;
    const char *const ja[]={"作成して","作成してください","を書いて","を作って","にまとめて","を構成して","を起草して","にして","整えて"};
    for(size_t i=0;i<sizeof(ja)/sizeof(*ja);i++)if(strstr(s,ja[i]))return true;
    return false;
}
static const char *section_marker(const char *s,const char **marker){
    const char *const forms[]={"with the following sections:","with sections:","with these sections:","sections:","構成：","構成:","見出し：","見出し:"};
    for(const char *p=s;*p;p++){
        for(size_t i=0;i<sizeof(forms)/sizeof(*forms);i++){
            bool boundary=p==s||(unsigned char)*p>=128||!isalnum((unsigned char)p[-1]);
            /* Bare English "sections:" is a control label, not an
               arbitrary topic phrase inside the writing command. */
            if(i==3&&p!=s&&!(p-s>=2&&p[-1]==' '&&p[-2]=='.'))continue;
            if(boundary&&starts(p,forms[i])){*marker=p;return p+strlen(forms[i]);}
        }
        /* Never scan inside an earlier ordinary source delimiter. */
        if(*p==':'||starts(p,"："))break;
    }
    return NULL;
}
/* Delimiters outside quotes are structural. Unicode names are retained,
 * with ASCII case-insensitive identity, never a topic vocabulary lookup. */
static size_t section_delimiter(const char *p){
    if(*p==';'||*p==',')return 1;
    if(starts(p,"；")||starts(p,"、")||starts(p,"，"))return 3;
    return 0;
}
static bool section_names(const char *s,OpenSection sections[SECTION_MAX],size_t *count,bool *valid){
    *valid=false;
    const char *start=s,*close=NULL;size_t close_n=0;
    for(const char *p=s;;){
        size_t sep=0;
        if(*p&&close){if(starts(p,close)){p+=close_n;close=NULL;continue;}}
        else if(*p=='"'){close="\"";close_n=1;p++;continue;}
        else if(starts(p,"「")){close="」";close_n=3;p+=3;continue;}
        else if(starts(p,"『")){close="』";close_n=3;p+=3;continue;}
        else sep=section_delimiter(p);
        if(!*p||sep){
            if(close||*count==SECTION_MAX)return true;
            char *name=line_trim(start,p);if(!name)return false;
            size_t n=strlen(name),edge=0;
            if(n>=2&&name[0]=='"'&&name[n-1]=='"')edge=1;
            else if(n>=6&&((starts(name,"「")&&starts(name+n-3,"」"))||(starts(name,"『")&&starts(name+n-3,"』"))))edge=3;
            if(edge){memmove(name,name+edge,n-2*edge);name[n-2*edge]=0;n-=2*edge;}
            if(!n||n>SECTION_NAME_MAX||strpbrk(name,"\r\n:")||strstr(name,"：")){free(name);return true;}
            for(size_t i=0;i<*count;i++)if(chat_equal(name,sections[i].name)){free(name);return true;}
            sections[(*count)++].name=name;
            if(!*p)break;
            p+=sep;start=p;continue;
        }
        p++;
    }
    *valid=*count>0;return true;
}
/* Explicit source markers are checked only at the control boundary. */
static const char *section_source(const char *s){
    const char *const markers[]={"Notes:","Source:","Material:","資料：","資料:","素材：","素材:"};
    for(size_t i=0;i<sizeof(markers)/sizeof(*markers);i++)if(starts(s,markers[i]))return s+strlen(markers[i]);
    return NULL;
}
static bool section_reference(const char *s){
    const char *const refs[]={"Use the reference","Use the reference.","From the reference","From the reference.","参照資料を使って","参照資料を使って。","参照資料から"};
    for(size_t i=0;i<sizeof(refs)/sizeof(*refs);i++)if(chat_equal(s,refs[i]))return true;
    return false;
}
static bool section_bind(OpenSection sections[SECTION_MAX],size_t count,const char *source,bool *valid){
    *valid=false;size_t active=SIZE_MAX;
    for(const char *p=source;*p;){
        const char *end=line_end(p);char *line=line_trim(p,end);if(!line)return false;
        const char *content=NULL;size_t match=SIZE_MAX;
        bool markdown=starts(line,"## ");
        for(size_t i=0;i<count;i++){
            const char *name=sections[i].name;size_t n=strlen(name);
            if(markdown&&chat_equal(line+3,name)){match=i;content="";break;}
            if(starts(line,name)){
                const char *tail=line+n;while(*tail==' '||*tail=='\t')tail++;
                if(*tail==':'||starts(tail,"：")){match=i;content=tail+(*tail==':'?1:3);break;}
            }
        }
        bool ok=true;
        if(match!=SIZE_MAX){
            active=match;char *value=chat_trim(content);if(!value){free(line);return false;}
            if(*value){ChatBuf *b=&sections[active].body;if(b->n)ok=cb_add(b,"\n\n");if(ok)ok=cb_add(b,value);}
            free(value);
        }else if(markdown||(*line&&active==SIZE_MAX)){free(line);return true;}
        else if(active!=SIZE_MAX){
            /* Carry continuation lines, including indentation and blank
             * lines, without interpreting their contents as commands. */
            ChatBuf *b=&sections[active].body;size_t n=(size_t)(end-p);
            if(n&&p[n-1]=='\r')n--;
            if(b->n)ok=cb_add(b,"\n");
            if(ok)ok=cb_addn(b,p,n);
        }
        free(line);if(!ok)return false;p=line_next(end);
    }
    for(size_t i=0;i<count;i++){
        ChatBuf *b=&sections[i].body;
        char *clean=chat_trim(b->s?b->s:"");if(!clean)return false;
        if(!*clean){free(clean);return true;}
        /* Remove only section-boundary whitespace, not internal spacing. */
        free(b->s);b->s=clean;b->n=strlen(clean);b->cap=b->n+1;
    }
    *valid=true;return true;
}
/* A structured writing request may delegate selection of section names.
 * Only the bounded control header is interpreted; the source is literal. */
static bool auto_compose(const Knowledge *k,const char *input,const char *reference,bool *handled,char **candidate,const char **used_source,const char **failure){
    const char *end=input;
    while(*end&&*end!='\n'&&*end!=':'&&!starts(end,"："))end++;
    if((size_t)(end-input)>CHAT_TEXT_MAX)return true;
    char *head=line_trim(input,end);if(!head)return false;
    bool en=chat_is_english(head);
    const char *const en_structure[]={"structured ","structure ","organize ","organise ","organize the ","organise the ","organize these ","organise these ","organize this ","organise this "};
    const char *const en_source[]={"from these notes","from the following notes","from this material","from the following material","from the source","from the reference","from the provided notes","the following notes","these notes","this material","the reference"};
    const char *const ja_structure[]={"構成","整理","構造化"};
    const char *const ja_source[]={"メモ","素材","資料","記述"};
    bool structure=false,material=false;
    const char *const *ss=en?en_structure:ja_structure,*const *ms=en?en_source:ja_source;
    size_t ns=en?sizeof(en_structure)/sizeof(*en_structure):sizeof(ja_structure)/sizeof(*ja_structure);
    size_t nm=en?sizeof(en_source)/sizeof(*en_source):sizeof(ja_source)/sizeof(*ja_source);
    for(size_t i=0;i<ns;i++)if(chat_contains(head,ss[i]))structure=true;
    for(size_t i=0;i<nm;i++)if(chat_contains(head,ms[i]))material=true;
    bool positive=writing_command(head)||starts(head,"organize ")||starts(head,"organise ")||starts(head,"structure ")||
        starts(head,"please organize ")||starts(head,"please organise ")||starts(head,"please structure ");
    if(!positive||!structure||!material){free(head);return true;}
    *handled=true;
    *failure=en?"Provide source material to organize, or retain a reference first.":"構成する素材を提示するか、先に参照資料を保持してください。";
    OutContract c={0};bool ok=contract_parse(head,&c);
    bool constrained=c.handled||c.unparsed_constraint;contract_free(&c);
    const char *const strict[]={"exactly ","at least ","at most ","without ","must include","do not ","in bullet points","as json","as a table","word limit","文字以内","文字で","語で","必ず","禁止","表形式","箇条書き","含めて"};
    for(size_t i=0;i<sizeof(strict)/sizeof(*strict);i++)if(chat_contains(head,strict[i]))constrained=true;
    if(!ok){free(head);return false;}
    if(constrained){*failure=en?"Additional output constraints on automatic document structure are not supported yet.":"自動構成と追加出力条件の組み合わせにはまだ対応していません。";free(head);return true;}
    bool from_ref=chat_contains(head,"from the reference")||chat_contains(head,"organize the reference")||
        chat_contains(head,"organise the reference")||chat_contains(head,"参照資料");
    free(head);
    if(*end){const char *raw=end+(*end=='\n'||*end==':'?1:3);while(isspace((unsigned char)*raw)||starts(raw,"　"))raw+=starts(raw,"　")?3:1;
        const char *marked=section_source(raw);
        if(marked)raw=marked;
        if(*raw){
            if(from_ref){*failure=en?"Select either new source material or the retained reference, not both.":"新しい素材と保持済み参照資料のどちらかを指定してください。";return true;}
            *used_source=raw;
        }
    }
    if(from_ref)*used_source=reference;
    if(!*used_source||!**used_source)return true;
    *failure=en?"No reliable structure could be inferred from the source; provide section names or clearer relationships.":"素材から確実な構成を抽出できません。見出し、または資料内の関係を明示してください。";
    return docplan_auto(k,*used_source,en,candidate);
}
/* If source headings are explicitly present, their scope is authoritative.
 * Otherwise use the semantic plan, requiring a unique association for every
 * span and rejecting incomplete or ambiguous section coverage. */
static bool has_explicit_sections(const OpenSection sections[SECTION_MAX],size_t count,const char *source,bool *explicit_source){
    *explicit_source=false;
    for(const char *p=source;*p;){
        const char *end=line_end(p);char *line=line_trim(p,end);if(!line)return false;
        if(starts(line,"## "))*explicit_source=true;
        for(size_t i=0;i<count&&!*explicit_source;i++)if(starts(line,sections[i].name)){
            const char *tail=line+strlen(sections[i].name);
            while(*tail==' '||*tail=='\t')tail++;
            if(*tail==':'||starts(tail,"："))*explicit_source=true;
        }
        free(line);if(*explicit_source)break;p=line_next(end);
    }
    return true;
}
bool section_compose(const Knowledge *k,const char *input,const char *reference,bool *handled,char **candidate,const char **used_source,const char **failure){
    *handled=false;*candidate=NULL;*used_source=NULL;*failure=NULL;
    const char *end=line_end(input);
    if((size_t)(end-input)>CHAT_TEXT_MAX)return auto_compose(k,input,reference,handled,candidate,used_source,failure);
    char *head=line_trim(input,end);if(!head)return false;
    if(!writing_command(head)){free(head);return auto_compose(k,input,reference,handled,candidate,used_source,failure);}
    const char *marker=NULL,*names=section_marker(head,&marker),*body=line_next(end);
    char *second=NULL;
    if(!names&&*end){
        const char *e2=line_end(body);
        if((size_t)(e2-body)<=CHAT_TEXT_MAX){
            second=line_trim(body,e2);if(!second){free(head);return false;}
            names=section_marker(second,&marker);
            if(names&&marker!=second)names=NULL;
            if(names)body=line_next(e2);
        }
    }
    if(!names){free(second);free(head);return auto_compose(k,input,reference,handled,candidate,used_source,failure);}
    *handled=true;bool en=chat_is_english(head),ok=true,valid=false;
    *failure=en?"Specify distinct section names and source material for every section.":"重複しない構成項目と、それぞれに対応する資料を指定してください。";
    OpenSection sections[SECTION_MAX]={0};size_t count=0;
    /* The open structure is a document operation, not permission to drop
     * other requested constraints. Unsupported compound headers stop here. */
    char *command=second?chat_dup(head):line_trim(head,marker);
    OutContract contract={0};
    if(!command||!contract_parse(command,&contract)){ok=false;goto done;}
    if(contract.handled||contract.unparsed_constraint){
        *failure=en?"Additional output constraints on the section plan are not supported yet.":"構成指定と追加の出力条件の組み合わせにはまだ対応していません。";goto done;
    }
    if(!(ok=section_names(names,sections,&count,&valid))||!valid)goto done;
    const char *source_end=line_end(body),*raw=body;
    while(raw<source_end){
        if(*raw==' '||*raw=='\t')raw++;
        else if(starts(raw,"　"))raw+=3;
        else break;
    }
    *used_source=section_source(raw);
    if(!*used_source){
        if((size_t)(source_end-raw)>CHAT_TEXT_MAX)goto done;
        char *source_header=line_trim(raw,source_end);if(!source_header){ok=false;goto done;}
        bool ref=section_reference(source_header);free(source_header);
        if(!ref||*line_next(source_end))goto done;
        *used_source=reference;
        if(!reference){*failure=en?"No reference has been provided.":"参照資料がまだありません。";goto done;}
    }
    bool explicit_source=false;
    if(!(ok=has_explicit_sections(sections,count,*used_source,&explicit_source)))goto done;
    if(explicit_source)ok=section_bind(sections,count,*used_source,&valid);
    else {
        const char *names[SECTION_MAX]={0};ChatBuf bodies[SECTION_MAX]={0};
        for(size_t i=0;i<count;i++)names[i]=sections[i].name;
        ok=docplan_bind(k,*used_source,names,count,bodies,en,&valid);
        for(size_t i=0;i<count;i++)sections[i].body=bodies[i];
        if(!valid)*failure=en?"Specify distinct section names and source material for every section. Unlabelled spans must map uniquely without breaking references.":"重複しない構成項目とそれぞれに対応する資料を指定してください。未分類の記述は参照関係を保ったまま一意に割り当てる必要があります。";
    }
    if(!ok||!valid)goto done;
    ChatBuf out={0};
    for(size_t i=0;i<count;i++){
        if(i)cb_add(&out,"\n\n");
        cb_fmt(&out,"## %s\n\n%s",sections[i].name,sections[i].body.s);
    }
    if(out.n>CHAT_DOCUMENT_MAX){free(out.s);goto done;}
    *candidate=cb_take(&out);ok=*candidate!=NULL;
done:
    contract_free(&contract);free(command);
    for(size_t i=0;i<count;i++){free(sections[i].name);free(sections[i].body.s);}
    free(second);free(head);return ok;
}
