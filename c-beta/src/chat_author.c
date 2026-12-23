/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Operand spans are not commands. Parsing is confined to the outer writing
 * request; quotation-aware connectors preserve literal coordinated content. */
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
static bool end(const char *s,const char *q){size_t n=strlen(s),z=strlen(q);return n>=z&&at(s+n-z,q);}
static void finish(char *s){size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='?'||s[n-1]=='!'))s[--n]=0;if(n>=3&&(end(s,"。")||end(s,"？")||end(s,"！")))s[n-3]=0;}
static char *span(const char *a,const char *b){if(b<a)return NULL;char *raw=chat_slice(a,(size_t)(b-a));char *s=raw?chat_trim(raw):NULL;free(raw);return s;}
static const char *unquoted(const char *s,const char *q){
    const char *close=NULL;
    for(const char *p=s;*p;){
        if(close&&at(p,close)){p+=strlen(close);close=NULL;continue;}
        if(!close){
            if(*p=='"'){close="\"";p++;continue;}
            if(at(p,"“")){close="”";p+=3;continue;}
            if(at(p,"「")){close="」";p+=3;continue;}
            if(at(p,"『")){close="』";p+=3;continue;}
            if(at(p,q))return p;
        }
        if(*p=='\\'&&p[1]&&close){p+=2;continue;}p++;
    }return NULL;
}
static void act_free(AuthorAct *a){free(a->content);free(a->reason);*a=(AuthorAct){0};}
void author_free(AuthorPlan *p){for(size_t i=0;i<p->count;i++)act_free(&p->acts[i]);free(p->recipient);free(p->subject);contract_free(&p->format);*p=(AuthorPlan){0};}
bool author_clone(const AuthorPlan *p,AuthorPlan *out){
    *out=*p;out->recipient=out->subject=NULL;out->count=0;out->format=(OutContract){0};
    memset(out->acts,0,sizeof(out->acts));
    if(!contract_clone(&p->format,&out->format))goto fail;
    if((p->recipient&&!(out->recipient=chat_dup(p->recipient)))||(p->subject&&!(out->subject=chat_dup(p->subject))))goto fail;
    for(size_t i=0;i<p->count;i++){
        const AuthorAct *a=&p->acts[i];AuthorAct *b=&out->acts[out->count++];
        *b=*a;b->content=b->reason=NULL;
        if((a->content&&!(b->content=chat_dup(a->content)))||(a->reason&&!(b->reason=chat_dup(a->reason))))goto fail;
    }return true;
fail:author_free(out);return false;
}
static bool role_value(const char *s){return s&&*s&&strlen(s)<=512&&!strpbrk(s,"\r\n:;?!")&&!chat_contains(s,"：");}
static bool recipient(AuthorPlan *p,const char *a,const char *b){
    char *v=span(a,b);if(!v)return false;finish(v);
    /* An anaphoric dative may refer to the already specified addressee,
       never create a new person or assign a gender. */
    bool pronoun=chat_equal(v,"them")||chat_equal(v,"him")||chat_equal(v,"her")||chat_equal(v,"you");
    if(!role_value(v)||(!p->recipient&&pronoun)||unquoted(v," about ")||unquoted(v," to ")||unquoted(v," and then ")){p->valid=false;free(v);return true;}
    if(p->recipient){if(!pronoun&&!chat_equal(p->recipient,v))p->valid=false;free(v);}
    else p->recipient=v;
    return true;
}
static bool add_act(AuthorPlan *p,AuthorKind kind,const char *a,const char *b,bool negative,bool proposition){
    if(p->count==AUTHOR_ACTS){p->valid=false;return true;}
    char *whole=span(a,b);if(!whole)return false;finish(whole);
    if(!*whole||strlen(whole)>CHAT_TEXT_MAX){free(whole);p->valid=false;return true;}
    AuthorAct *act=&p->acts[p->count++];act->kind=kind;act->negative=negative;act->proposition=proposition;
    /* Keep causal complements inside content where their scope is
       ambiguous. Requests/thanks/apologies can expressly supply a reason;
       a proposition containing "because" remains the complete proposition. */
    const char *because=(kind==AU_REQUEST&&!negative)?unquoted(whole," because "):NULL;
    if(because&&because>whole&&because[9]){
        act->content=span(whole,because);act->reason=chat_dup(because+9);free(whole);
        if(!act->content||!act->reason)return false;
    }else act->content=whole;
    return true;
}
typedef struct {const char *prefix;AuthorKind kind;const char *delimiter;bool proposition,optional_recipient;} Binding;
static const Binding bindings[]={
    {"asking ",AU_REQUEST," to ",false,false},{"requesting that ",AU_PROPOSE,NULL,true,true},
    {"requesting ",AU_REQUEST_NOUN,NULL,false,true},
    {"informing ",AU_INFORM," that ",true,false},{"telling ",AU_INFORM," that ",true,false},
    {"letting ",AU_INFORM," know that ",true,false},{"announcing that ",AU_INFORM,NULL,true,true},
    {"announcing ",AU_INFORM,NULL,false,true},{"explaining that ",AU_INFORM,NULL,true,true},
    {"stating that ",AU_INFORM,NULL,true,true},{"confirming that ",AU_CONFIRM,NULL,true,true},
    {"confirming ",AU_CONFIRM,NULL,false,true},
    {"thanking ",AU_THANK," for ",false,false},{"apologizing to ",AU_APOLOGIZE," for ",false,false},
    {"apologising to ",AU_APOLOGIZE," for ",false,false},{"apologizing for ",AU_APOLOGIZE,NULL,false,true},
    {"apologising for ",AU_APOLOGIZE,NULL,false,true},
    {"inviting ",AU_INVITE," to ",false,false},{"reminding ",AU_REMIND," to ",false,false},
    {"congratulating ",AU_CONGRATULATE," on ",false,false},{"offering to ",AU_OFFER,NULL,false,true},
    {"proposing that ",AU_PROPOSE,NULL,true,true},{"proposing to ",AU_PROPOSE,NULL,false,true},
    {"declining ",AU_DECLINE,NULL,false,true},{"accepting ",AU_ACCEPT,NULL,false,true},
    /* Direct/infinitival surfaces share exactly the same action bindings. */
    {"ask ",AU_REQUEST," to ",false,false},{"request that ",AU_PROPOSE,NULL,true,true},
    {"request ",AU_REQUEST_NOUN,NULL,false,true},{"inform ",AU_INFORM," that ",true,false},
    {"tell ",AU_INFORM," that ",true,false},{"let ",AU_INFORM," know that ",true,false},
    {"announce that ",AU_INFORM,NULL,true,true},{"announce ",AU_INFORM,NULL,false,true},
    {"explain that ",AU_INFORM,NULL,true,true},{"state that ",AU_INFORM,NULL,true,true},
    {"confirm that ",AU_CONFIRM,NULL,true,true},{"confirm ",AU_CONFIRM,NULL,false,true},
    {"thank ",AU_THANK," for ",false,false},{"apologize to ",AU_APOLOGIZE," for ",false,false},
    {"apologise to ",AU_APOLOGIZE," for ",false,false},{"apologize for ",AU_APOLOGIZE,NULL,false,true},
    {"apologise for ",AU_APOLOGIZE,NULL,false,true},{"invite ",AU_INVITE," to ",false,false},
    {"remind ",AU_REMIND," to ",false,false},{"congratulate ",AU_CONGRATULATE," on ",false,false},
    {"offer to ",AU_OFFER,NULL,false,true},{"propose that ",AU_PROPOSE,NULL,true,true},
    {"propose to ",AU_PROPOSE,NULL,false,true},{"decline ",AU_DECLINE,NULL,false,true},{"accept ",AU_ACCEPT,NULL,false,true}
};
static const Binding *binding(const char *s){for(size_t i=0;i<sizeof(bindings)/sizeof(*bindings);i++)if(at(s,bindings[i].prefix))return &bindings[i];return NULL;}
static const char *first_act(const char *s){
    const char *best=NULL;
    for(size_t i=0;i<sizeof(bindings)/sizeof(*bindings);i++){
        const char *a=s;
        while((a=unquoted(a,bindings[i].prefix))){
            if(a==s||isspace((unsigned char)a[-1])||a[-1]==','){if(!best||a<best)best=a;break;}a++;
        }
    }return best;
}
static const char *next_act(const char *s,const char **next){
    const char *const marks[]={" and also "," and then "," and ",", and ",", ","; ", ". Then ", ". ", "\n"};
    const char *best=NULL;*next=NULL;
    for(size_t i=0;i<sizeof(marks)/sizeof(*marks);i++){
        const char *a=s;
        while((a=unquoted(a,marks[i]))){
            const char *tail=a+strlen(marks[i]);if(binding(tail)){if(!best||a<best){best=a;*next=tail;}break;}a=tail;
        }
    }return best;
}
static bool parse_en_acts(AuthorPlan *p,const char *s){
    const char *a=s;
    while(*a&&p->valid){
        const Binding *b=binding(a);if(!b){p->valid=false;return true;}
        const char *next=NULL,*z=next_act(a+strlen(b->prefix),&next);if(!z)z=a+strlen(a);
        const char *content=a+strlen(b->prefix);
        bool neg=false,proposition=b->proposition;const char *possessive=NULL;
        if(b->delimiter){
            const char *d=unquoted(content,b->delimiter);size_t width=strlen(b->delimiter);
            if(b->kind==AU_REMIND){
                const char *t=unquoted(content," that ");if(t&&(!d||t<d)){d=t;width=6;proposition=true;}
            }
            /* Explicit "asking Name not to ..." is an excluded action, not
               a recipient named 'Name not'. */
            if(b->kind==AU_REQUEST&&d&&d-content>=4&&at(d-4," not ")){
                if(!recipient(p,content,d-4))return false;
                neg=true;
            }else if(d&&d<z){
                if(!recipient(p,content,d))return false;
                if(b->kind==AU_THANK||b->kind==AU_CONGRATULATE){
                    char *who=span(content,d);if(!who)return false;
                    if(chat_equal(who,"him"))possessive="his ";
                    else if(chat_equal(who,"her"))possessive="her ";
                    else if(chat_equal(who,"them"))possessive="their ";
                    free(who);
                }
            }
            else{p->valid=false;return true;}
            if(!d||d>=z){p->valid=false;return true;}content=d+width;
            if(b->kind==AU_REQUEST&&at(content,"not ")){neg=true;content+=4;}
        }
        if(content>=z){p->valid=false;return true;}
        if(possessive&&at(content,possessive)){
            ChatBuf phrase={0};cb_add(&phrase,"your ");cb_addn(&phrase,content+strlen(possessive),(size_t)(z-content)-strlen(possessive));
            bool ok=!phrase.failed&&add_act(p,b->kind,phrase.s,phrase.s+phrase.n,neg,proposition);free(phrase.s);if(!ok)return false;
        }else if(!add_act(p,b->kind,content,z,neg,proposition))return false;
        if(!next)break;
        a=next;
    }return true;
}
static const char *command_head(const char *s){
    const char *const polite[]={"please ","could you ","can you ","would you ","help me "};
    for(size_t pass=0;pass<2;pass++)for(size_t i=0;i<5;i++)if(at(s,polite[i])){s+=strlen(polite[i]);break;}
    const char *const wants[]={"i need ","i would like ","i'd like ","i want ","could i get ","can i have "};
    for(size_t i=0;i<sizeof(wants)/sizeof(*wants);i++)if(at(s,wants[i]))return s+strlen(wants[i]);
    const char *const verbs[]={"write ","draft ","compose ","prepare ","create ","generate ","craft "};
    for(size_t i=0;i<sizeof(verbs)/sizeof(*verbs);i++)if(at(s,verbs[i]))return s+strlen(verbs[i]);
    return NULL;
}
static bool parse_en_author(const char *input,AuthorPlan *p){
    const char *a=command_head(input);if(!a)return true;
    if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;else if(at(a,"the "))a+=4;
    const struct {const char *s;AuthorTone t;} styles[]={{"formal ",AU_FORMAL},{"professional ",AU_FORMAL},{"polite ",AU_FORMAL},{"respectful ",AU_FORMAL},{"friendly ",AU_FRIENDLY},{"casual ",AU_FRIENDLY},{"warm ",AU_FRIENDLY},{"brief ",AU_BRIEF},{"short ",AU_BRIEF},{"concise ",AU_BRIEF}};
    for(size_t pass=0;pass<3;pass++){bool found=false;for(size_t i=0;i<sizeof(styles)/sizeof(*styles);i++)if(at(a,styles[i].s)){if(styles[i].t==AU_BRIEF)p->brief=true;else p->tone=styles[i].t;a+=strlen(styles[i].s);found=true;break;}if(!found)break;}
    const struct {const char *s;AuthorGenre g;} genres[]={{"email ",AU_EMAIL},{"e-mail ",AU_EMAIL},{"letter ",AU_EMAIL},{"message ",AU_MESSAGE},{"note ",AU_MESSAGE},{"reply ",AU_MESSAGE},{"response ",AU_MESSAGE},{"notice ",AU_NOTICE},{"announcement ",AU_NOTICE},{"memo ",AU_NOTICE},{"memorandum ",AU_NOTICE},{"speech ",AU_SPEECH},{"invitation ",AU_MESSAGE},{"apology ",AU_MESSAGE},{"thank-you note ",AU_MESSAGE}};
    bool genre=false;
    for(size_t i=0;i<sizeof(genres)/sizeof(*genres);i++)if(at(a,genres[i].s)){p->genre=genres[i].g;a+=strlen(genres[i].s);genre=true;break;}
    if(!genre)return true;
    /* Labeled notes, prior-source operations and ordinary topic-writing
       belong to existing source/generation paths. */
    const char *act=first_act(a);if(!act)return true;
    const char *colon=unquoted(a,":");const char *head_end=act;
    if(colon&&colon<act){
        const char *body=colon+1;while(isspace((unsigned char)*body))body++;
        if(body!=act||!binding(body))return true;
        head_end=colon;
    }else if(act>a+3&&at(act-3,"to "))head_end=act-3;
    if(a!=head_end&&!at(a,"to ")&&!at(a,"for "))return true;
    p->handled=true;p->valid=true;
    const char *rec=a+(at(a,"to ")?3:at(a,"for ")?4:0);
    if(rec<head_end&&!recipient(p,rec,head_end))return false;
    return p->valid?parse_en_acts(p,act):true;
}
static bool parse_ja_author(const char *input,AuthorPlan *p){
    const struct {const char *s;AuthorGenre g;} genres[]={{"メールを書いて",AU_EMAIL},{"メールを作成して",AU_EMAIL},{"メールを作って",AU_EMAIL},{"手紙を書いて",AU_EMAIL},{"メッセージを書いて",AU_MESSAGE},{"メッセージを作って",AU_MESSAGE},{"文面を書いて",AU_MESSAGE},{"通知文を書いて",AU_NOTICE},{"案内文を作って",AU_NOTICE}};
    const char *z=NULL;size_t width=0;
    for(size_t i=0;i<sizeof(genres)/sizeof(*genres);i++){const char *x=unquoted(input,genres[i].s);if(x&&(!z||x<z)){z=x;width=strlen(genres[i].s);p->genre=genres[i].g;}}
    if(!z||z==input)return true;
    const char *tail=z+width;
    if(*tail&&!chat_equal(tail,"ください")&&!chat_equal(tail,"ください。")&&!chat_equal(tail,"ください！")&&!chat_equal(tail,"。")&&!chat_equal(tail,"！")&&!chat_equal(tail,"？"))return true;
    char *head=span(input,z);if(!head)return false;
    if(at(head,"丁寧に")){p->tone=AU_FORMAL;memmove(head,head+9,strlen(head+9)+1);}
    if(at(head,"短く")){p->brief=true;memmove(head,head+6,strlen(head+6)+1);}
    if(unquoted(head,":")||unquoted(head,"：")){free(head);return true;}
    const struct {const char *tail;AuthorKind kind;bool proposition;} forms[]={
        {"と伝える",AU_INFORM,true},{"と知らせる",AU_INFORM,true},{"ことを伝える",AU_INFORM,true},
        {"よう依頼する",AU_REQUEST,false},{"ようお願いする",AU_REQUEST,false},{"を依頼する",AU_REQUEST_NOUN,false},{"をお願いする",AU_REQUEST_NOUN,false},
        {"のお礼を伝える",AU_THANK,false},{"について謝罪する",AU_APOLOGIZE,false},{"についてお詫びする",AU_APOLOGIZE,false},
        {"に案内する",AU_INVITE,false},{"に招待する",AU_INVITE,false},{"について確認する",AU_CONFIRM,false}
    };
    size_t match=SIZE_MAX;for(size_t i=0;i<sizeof(forms)/sizeof(*forms);i++)if(end(head,forms[i].tail)){match=i;break;}
    if(match==SIZE_MAX){free(head);return true;}
    const char *a=unquoted(head,"に");if(!a||a==head){free(head);return true;}
    const char *stop=head+strlen(head)-strlen(forms[match].tail);
    if(a+3>=stop){free(head);return true;}
    p->handled=p->valid=true;bool ok=recipient(p,head,a);
    const char *part=a+3;
    /* Explicitly linked notice and subsequent request; no corresponding
       data addition or inference from the mentioned content. */
    const char *link=unquoted(part,"と伝え、");
    if(link&&link<stop){ok=ok&&add_act(p,AU_INFORM,part,link,false,true);part=link+strlen("と伝え、");}
    if(ok)ok=add_act(p,forms[match].kind,part,stop,false,forms[match].proposition);
    free(head);return ok;
}
bool author_parse(const char *input,AuthorPlan *p){
    *p=(AuthorPlan){0};p->english=chat_is_english(input);
    bool ok=p->english?parse_en_author(input,p):parse_ja_author(input,p);
    if(p->handled&&!p->count)p->valid=false;
    if(!ok)author_free(p);
    return ok;
}
static bool edit_start(const char *input,const char **tail,AuthorTone *tone,AuthorGenre *genre,bool *style,bool *family){
    const char *const h[]={"make the draft ","make the message ","rewrite the draft in a ","revise the draft to be ","下書きをもっと","下書きを"};
    const char *a=NULL;for(size_t i=0;i<sizeof(h)/sizeof(*h);i++)if(at(input,h[i])){a=input+strlen(h[i]);break;}
    if(!a)return false;
    const struct {const char *s;AuthorTone t;} tones[]={{"more formal",AU_FORMAL},{"formal",AU_FORMAL},{"more professional",AU_FORMAL},{"professional",AU_FORMAL},{"more polite",AU_FORMAL},{"friendlier",AU_FRIENDLY},{"more friendly",AU_FRIENDLY},{"more casual",AU_FRIENDLY},{"more concise",AU_BRIEF},{"shorter",AU_BRIEF},{"brief",AU_BRIEF},{"丁寧に",AU_FORMAL},{"親しみやすく",AU_FRIENDLY},{"短く",AU_BRIEF}};
    for(size_t i=0;i<sizeof(tones)/sizeof(*tones);i++)if(at(a,tones[i].s)){*tone=tones[i].t;*tail=a+strlen(tones[i].s);*style=true;return true;}
    const struct {const char *s;AuthorGenre g;} forms[]={{"an email",AU_EMAIL},{"a letter",AU_EMAIL},{"a message",AU_MESSAGE},{"an announcement",AU_NOTICE},{"a notice",AU_NOTICE},{"a speech",AU_SPEECH}};
    for(size_t i=0;i<sizeof(forms)/sizeof(*forms);i++)if(at(a,forms[i].s)){*genre=forms[i].g;*tail=a+strlen(forms[i].s);*family=true;return true;}
    return false;
}
static bool terminal(const char *s){return !*s||chat_equal(s,".")||chat_equal(s,"!")||chat_equal(s,"。")||chat_equal(s,"して")||chat_equal(s,"して。")||chat_equal(s,"してください");}
bool author_edit(const char *input,const AuthorPlan *prior,AuthorPlan *p){
    *p=(AuthorPlan){0};if(!prior)return true;
    const char *tail=NULL;AuthorTone tone=AU_NEUTRAL;AuthorGenre family=AU_MESSAGE;bool style=false,genre=false;
    if(edit_start(input,&tail,&tone,&family,&style,&genre)&&terminal(tail)){
        if(!author_clone(prior,p))return false;
        p->handled=p->editing=true;if(style){if(tone==AU_BRIEF)p->brief=true;else p->tone=tone;}if(genre)p->genre=family;return true;
    }
    const char *const heads[]={"change the draft recipient to ","change the recipient of the draft to ","address the draft to ","下書きの宛先を"};
    for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(input,heads[i])){
        if(!author_clone(prior,p))return false;
        p->handled=p->editing=true;
        char *v=chat_trim(input+strlen(heads[i]));if(!v){author_free(p);return false;}finish(v);
        if(i==3&&end(v,"に変更して"))v[strlen(v)-strlen("に変更して")]=0;
        if(!role_value(v)){p->valid=false;free(v);return true;}
        free(p->recipient);p->recipient=v;return true;
    }
    const char *const add[]={"add to the draft: ","add to the message: ","add a request to the draft to ","add a reminder to the draft to "};
    for(size_t i=0;i<4;i++)if(at(input,add[i])){
        const char *a=input+strlen(add[i]);
        if(i<2&&!binding(a))return true;
        if(!author_clone(prior,p))return false;
        p->handled=p->editing=true;
        bool ok=i<2?parse_en_acts(p,a):add_act(p,i==2?AU_REQUEST:AU_REMIND,a,a+strlen(a),false,false);
        if(!ok)author_free(p);
    return ok;
    }
    const char *const remove[]={"remove the request from the draft","remove the apology from the draft","remove the invitation from the draft","remove the confirmation from the draft","remove the reminder from the draft"};
    const AuthorKind kinds[]={AU_REQUEST,AU_APOLOGIZE,AU_INVITE,AU_CONFIRM,AU_REMIND};
    for(size_t i=0;i<5;i++)if(at(input,remove[i])&&terminal(input+strlen(remove[i]))){
        if(!author_clone(prior,p))return false;
        p->handled=p->editing=true;size_t n=0,index=0;
        for(size_t j=0;j<p->count;j++)if(p->acts[j].kind==kinds[i]||(kinds[i]==AU_REQUEST&&p->acts[j].kind==AU_REQUEST_NOUN)){n++;index=j;}
        if(n!=1||p->count==1){p->valid=false;return true;}
        act_free(&p->acts[index]);memmove(p->acts+index,p->acts+index+1,(p->count-index-1)*sizeof(*p->acts));p->acts[--p->count]=(AuthorAct){0};return true;
    }
    return true;
}
/* A realization chooses a surface for each act and register, without
 * introducing a new proposition about the domain or its participants. */
static bool render_act(ChatBuf *b,const AuthorPlan *p,const AuthorAct *a,bool alternate,bool list){
    const char *v=a->content;bool formal=p->tone==AU_FORMAL,brief=p->brief||p->tone==AU_BRIEF,friendly=p->tone==AU_FRIENDLY,en=p->english;
    bool ok=true;
    if(en&&a->reason)ok=cb_fmt(b,list?"The reason is that %s. ":"The reason is that %s.\n\n",a->reason);
    if(!ok)return false;
    /* Alternate structural surfaces retain the same explicit act,
     * participants, content, polarity and reason. No new substantive
     * claim is available to a realizer merely because it needs words. */
    if(alternate&&en){
        switch(a->kind){
        case AU_REQUEST:return cb_fmt(b,a->negative?"Please do not %s.":formal?"Would you kindly %s?":"Please %s.",v);
        case AU_REQUEST_NOUN:return cb_fmt(b,formal?"May I request %s?":"Could I request %s?",v);
        case AU_INFORM:
            if(a->proposition)return cb_fmt(b,formal?"Please note that %s.":friendly?"Just to let you know, %s.":"%s.",v);
            return cb_fmt(b,"Here is the announcement: %s.",v);
        case AU_THANK:return cb_fmt(b,formal?"Thank you for %s.":friendly?"Many thanks for %s!":"Thanks for %s.",v);
        case AU_APOLOGIZE:return cb_fmt(b,formal?"I sincerely apologize for %s.":"My apologies for %s.",v);
        case AU_INVITE:return cb_fmt(b,formal?"Please accept this invitation to %s.":"I'd like to invite you to %s.",v);
        case AU_CONFIRM:return cb_fmt(b,a->proposition?"This confirms that %s.":"I wish to confirm %s.",v);
        case AU_REMIND:return cb_fmt(b,a->proposition?"Please remember that %s.":"Please remember to %s.",v);
        case AU_CONGRATULATE:return cb_fmt(b,formal?"Please accept my congratulations on %s.":"My congratulations on %s!",v);
        case AU_OFFER:return cb_fmt(b,"I would like to offer to %s.",v);
        case AU_PROPOSE:return cb_fmt(b,a->proposition?"My proposal is that %s.":"My proposal is to %s.",v);
        case AU_DECLINE:return cb_fmt(b,formal?"Regrettably, I must decline %s.":"I regret having to decline %s.",v);
        case AU_ACCEPT:return cb_fmt(b,"I gladly accept %s.",v);
        }
    }
    if(alternate&&!en){
        switch(a->kind){
        case AU_REQUEST:return cb_fmt(b,formal?"お手数ですが、%sようお願いいたします。":"%sようお願いいたします。",v);
        case AU_REQUEST_NOUN:return cb_fmt(b,"%sをお願いいたします。",v);
        case AU_INFORM:return cb_fmt(b,formal?"ご連絡事項は、%sということです。":"お知らせしたいのは、%sということです。",v);
        case AU_THANK:return cb_fmt(b,"%sについてお礼申し上げます。",v);
        case AU_APOLOGIZE:return cb_fmt(b,"%sについてお詫びいたします。",v);
        case AU_CONFIRM:return cb_fmt(b,"恐れ入りますが、%sについて確認させてください。",v);
        default:break;
        }
    }
    if(en){
        switch(a->kind){
        case AU_REQUEST:if(a->negative)return cb_fmt(b,"Please do not %s.",v);return cb_fmt(b,formal?"Would you please %s%s?":brief?"Please %s%s.":"Could you %s%s?",a->negative?"not ":"",v);
        case AU_REQUEST_NOUN:return cb_fmt(b,formal?"I would like to request %s.":"I'd like to request %s.",v);
        case AU_INFORM:return cb_fmt(b,p->genre==AU_NOTICE?(a->proposition?"Notice: %s.":"We announce %s."):a->proposition?(formal?"I am writing to let you know that %s.":"I wanted to let you know that %s."):"I am writing to announce %s.",v);
        case AU_THANK:return cb_fmt(b,formal?"I would like to thank you for %s.":friendly?"Thanks so much for %s!":"Thank you for %s.",v);
        case AU_APOLOGIZE:return cb_fmt(b,formal?"Please accept my apologies for %s.":"I'm sorry for %s.",v);
        case AU_INVITE:return cb_fmt(b,formal?"I would like to invite you to %s.":friendly?"I'd love to invite you to %s!":"You are invited to %s.",v);
        case AU_CONFIRM:return cb_fmt(b,a->proposition?"I am writing to confirm that %s.":"I would like to confirm %s.",v);
        case AU_REMIND:return cb_fmt(b,a->proposition?"This is a reminder that %s.":formal?"May I kindly remind you to %s?":"A reminder to %s.",v);
        case AU_CONGRATULATE:return cb_fmt(b,"Congratulations on %s!",v);
        case AU_OFFER:return cb_fmt(b,"I would be happy to %s.",v);
        case AU_PROPOSE:return cb_fmt(b,a->proposition?"I propose that %s.":"I propose to %s.",v);
        case AU_DECLINE:return cb_fmt(b,formal?"I regret that I must decline %s.":"I'm sorry, but I must decline %s.",v);
        case AU_ACCEPT:return cb_fmt(b,"I am happy to accept %s.",v);
        }
    }else{
        switch(a->kind){
        case AU_REQUEST:return cb_fmt(b,formal?"恐れ入りますが、%sようお願いいたします。":"%sようお願いします。",v);
        case AU_REQUEST_NOUN:return cb_fmt(b,formal?"%sをお願いできますでしょうか。":"%sをお願いします。",v);
        case AU_INFORM:return cb_fmt(b,p->genre==AU_NOTICE?"%sことをお知らせします。":formal?"%sことをご連絡いたします。":"%sことをお知らせします。",v);
        case AU_THANK:return cb_fmt(b,formal?"%sについて、心より感謝申し上げます。":"%sについて、ありがとうございます。",v);
        case AU_APOLOGIZE:return cb_fmt(b,formal?"%sにつきまして、お詫び申し上げます。":"%sについて、申し訳ありません。",v);
        case AU_INVITE:return cb_fmt(b,"%sにご招待いたします。",v);
        case AU_CONFIRM:return cb_fmt(b,"%sについて確認させてください。",v);
        case AU_REMIND:return cb_fmt(b,"%sについて、改めてご確認をお願いいたします。",v);
        case AU_CONGRATULATE:return cb_fmt(b,"%s、おめでとうございます。",v);
        case AU_OFFER:return cb_fmt(b,"%sことは可能です。",v);
        case AU_PROPOSE:return cb_fmt(b,"%sことを提案します。",v);
        case AU_DECLINE:return cb_fmt(b,"%sについては辞退させてください。",v);
        case AU_ACCEPT:return cb_fmt(b,"%sをお受けいたします。",v);
        }
    }return false;
}
/* Independent author act realizations share the creative composer.
 * Header/footer layout and optional courtesy vary, all acts remain. */
static bool author_parts(const AuthorPlan *p,unsigned options,SurfacePlan *parts,char *owned[SURFACE_UNITS][SURFACE_ALTS],char **proof){
    ChatBuf b={0},e={0};bool en=p->english,formal=p->tone==AU_FORMAL,brief=p->brief||p->tone==AU_BRIEF;
    bool list=p->format.bullets||p->format.numbered||(p->format.range[OUT_ITEMS].active&&p->format.range[OUT_ITEMS].min);
    bool ok=cb_fmt(&e,"genre=%u; tone=%u; language=%s; recipient=%s; layout=%u\n",(unsigned)p->genre,(unsigned)p->tone,en?"en":"ja",p->recipient?p->recipient:"(not specified)",options);
    if(p->genre==AU_EMAIL||p->genre==AU_MESSAGE){
        if(en){if(p->recipient)ok=ok&&cb_fmt(&b,formal||p->genre==AU_EMAIL?"Dear %s,\n\n":"Hi %s,\n\n",p->recipient);else if(p->genre==AU_EMAIL)ok=ok&&cb_add(&b,"Hello,\n\n");}
        else if(p->recipient)ok=ok&&cb_fmt(&b,"%s%s\n\n",p->recipient,end(p->recipient,"様")||end(p->recipient,"さん")||end(p->recipient,"先生")||end(p->recipient,"御中")?"":formal?"様":"さん");
    }else if(p->recipient)ok=ok&&cb_fmt(&b,en?"To %s\n\n":"%sへ\n\n",p->recipient);
    if(ok&&p->subject)ok=cb_fmt(&b,en?"Subject: %s\n\n":"件名：%s\n\n",p->subject);
    if(ok&&b.n){
        owned[0][0]=cb_take(&b);ok=owned[0][0]!=NULL;parts->units[0]=(SurfaceUnit){{owned[0][0]},1,""};parts->n=1;
    }else{free(b.s);b=(ChatBuf){0};}
    for(size_t i=0;i<p->count&&ok;i++){
        if(parts->n>=SURFACE_UNITS){ok=false;break;}
        const AuthorAct *a=&p->acts[i];size_t q=parts->n++;
        SurfaceUnit *u=&parts->units[q];u->join=i?(list?"\n":brief||(options&2u)?" ":"\n\n"):"";u->count=2;
        for(unsigned alt=0;alt<2&&ok;alt++){
            ChatBuf act={0};if(list){if(p->format.numbered)ok=cb_fmt(&act,"%zu. ",i+1);else ok=cb_add(&act,"- ");}
            if(ok)ok=render_act(&act,p,a,alt!=0,list);
            if(ok){owned[q][alt]=cb_take(&act);ok=owned[q][alt]!=NULL;}else free(act.s);
            u->alt[alt]=owned[q][alt];
        }
        if(ok)ok=cb_fmt(&e,"%zu kind=%u; negated=%u; proposition=%u; content=%s",i+1,(unsigned)a->kind,(unsigned)a->negative,(unsigned)a->proposition,a->content);
        if(ok&&a->reason)ok=cb_fmt(&e,"; reason=%s",a->reason);
        if(ok)ok=cb_add(&e,"\n");
    }
    if(ok&&p->genre==AU_EMAIL&&!brief){
        if(parts->n>=SURFACE_UNITS)ok=false;
        else{
            size_t q=parts->n++;const char *closing=en?(formal?(options&1u?"Kind regards,":"Thank you for your consideration.\n\nKind regards,"):(options&1u?"Regards,":"Best regards,")):"よろしくお願いいたします。";
            parts->units[q]=(SurfaceUnit){{closing},1,"\n\n"};
        }
    }
    if(ok&&e.n<=CHAT_DOCUMENT_MAX){*proof=cb_take(&e);ok=*proof!=NULL;}else{free(e.s);ok=false;}
    return ok;
}
static void author_parts_free(char *owned[SURFACE_UNITS][SURFACE_ALTS]){
    for(size_t i=0;i<SURFACE_UNITS;i++)for(size_t j=0;j<SURFACE_ALTS;j++)free(owned[i][j]);
}
bool author_render(const AuthorPlan *p,char **candidate,char **proof){
    *candidate=*proof=NULL;if(!p->valid||!p->count)return true;
    SurfacePlan parts={0};char *owned[SURFACE_UNITS][SURFACE_ALTS]={{0}};ChatBuf b={0};
    bool ok=author_parts(p,0,&parts,owned,proof);
    for(size_t i=0;i<parts.n&&ok;i++)ok=cb_add(&b,parts.units[i].join)&&cb_add(&b,parts.units[i].alt[0]);
    if(ok&&b.n<=CHAT_DOCUMENT_MAX){*candidate=cb_take(&b);ok=*candidate!=NULL;}else{free(b.s);ok=false;}
    author_parts_free(owned);if(!ok){free(*candidate);free(*proof);*candidate=*proof=NULL;}return ok;
}
bool author_satisfy(const AuthorPlan *p,char **candidate,char **proof,char **observation,bool *fulfilled,char **base){
    *candidate=*proof=*observation=NULL;*fulfilled=false;*base=NULL;
    if(!p->valid||!p->count)return true;
    if(!p->format.handled){
        bool ok=author_render(p,candidate,proof);
        if(ok&&*candidate){*base=chat_dup(*candidate);ok=*base!=NULL;*fulfilled=ok;}
        if(!ok){free(*candidate);free(*proof);*candidate=*proof=NULL;}return ok;
    }
    bool ok=true;
    for(unsigned option=0;option<4&&ok&&!*fulfilled;option++){
        SurfacePlan parts={0};char *owned[SURFACE_UNITS][SURFACE_ALTS]={{0}};
        char *raw=NULL,*out=NULL,*obs=NULL,*plan=NULL;bool pass=false;
        ok=author_parts(p,option,&parts,owned,&plan);
        if(ok)ok=contract_compose(&p->format,&parts,&raw,&out,&pass,&obs);
        if(ok&&(pass||!*candidate)){
            free(*base);free(*candidate);free(*observation);free(*proof);
            *base=raw;*candidate=out;*observation=obs;*proof=plan;raw=out=obs=plan=NULL;*fulfilled=pass;
        }
        free(raw);free(out);free(obs);free(plan);author_parts_free(owned);
        if(p->format.contradictory||p->format.unparsed_constraint)break;
    }
    if(!ok){free(*base);free(*candidate);free(*proof);free(*observation);*base=*candidate=*proof=*observation=NULL;*fulfilled=false;}
    return ok;
}
