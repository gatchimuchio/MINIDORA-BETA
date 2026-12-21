/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_plan.h"
typedef enum { N_FIND,N_REPAIR,N_DELIVER,N_LEARN,N_EXPLORE,N_PROTECT } Goal;
typedef enum { A_LOOK,A_FIND,A_INSPECT,A_TOOLS,A_REPAIR,A_VERIFY,A_ROUTE,A_GO,A_DELIVER,A_ASK,A_STUDY,A_RECORD,A_PROTECT,A_RECHECK } Act;
enum {
    S_CLUE=1u<<0,S_FOUND=1u<<1,S_INSPECTED=1u<<2,S_TOOLS=1u<<3,
    S_REPAIRED=1u<<4,S_VERIFIED=1u<<5,S_ROUTE=1u<<6,S_ARRIVED=1u<<7,
    S_DELIVERED=1u<<8,S_GUIDE=1u<<9,S_LEARNED=1u<<10,S_RECORDED=1u<<11,
    S_PROTECTED=1u<<12,S_RISK=1u<<13
};
typedef struct {
    char *hero,*focus,*theme,*destination;
    Goal goal;bool en,brief,explicit_goal,unsupported;
} Story;
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
static const char *find(const char *s,const char *q){for(;*s;s++)if(at(s,q))return s;return NULL;}
static bool cut(char *s,const char *q){size_t a=strlen(s),b=strlen(q);if(a<b||!at(s+a-b,q))return false;s[a-b]=0;return true;}
static void clean(char *s){size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='?'||s[n-1]=='!'))s[--n]=0;cut(s,"。");cut(s,"？");cut(s,"！");}
static char *span(const char *a,const char *end){char *x=chat_slice(a,end?(size_t)(end-a):strlen(a));if(!x)return NULL;char *t=chat_trim(x);free(x);if(t)clean(t);return t;}
static void story_free(Story *s){free(s->hero);free(s->focus);free(s->theme);free(s->destination);*s=(Story){0};}
static bool any(const char *s,const char *const *w,size_t n){for(size_t i=0;i<n;i++)if(chat_contains(s,w[i]))return true;return false;}
typedef struct {const char *verb;Goal goal;} GoalWord;
static const GoalWord en_goals[]={{"find ",N_FIND},{"discover ",N_FIND},{"look for ",N_FIND},{"repair ",N_REPAIR},{"fix ",N_REPAIR},{"deliver ",N_DELIVER},{"bring ",N_DELIVER},{"learn ",N_LEARN},{"explore ",N_EXPLORE},{"protect ",N_PROTECT},{"save ",N_PROTECT}};
static const GoalWord ja_goals[]={{"探す",N_FIND},{"見つける",N_FIND},{"発見する",N_FIND},{"修理する",N_REPAIR},{"直す",N_REPAIR},{"届ける",N_DELIVER},{"学ぶ",N_LEARN},{"調べる",N_EXPLORE},{"探索する",N_EXPLORE},{"守る",N_PROTECT}};
static bool parse_en(Story *s,const char *input){
    const char *p=input;if(at(p,"please "))p+=7;if(at(p,"could you "))p+=10;if(at(p,"can you "))p+=8;
    const char *const starts[]={"write ","create ","compose ","tell ","make ","generate ","give me "};
    bool request=false;for(size_t i=0;i<sizeof(starts)/sizeof(*starts);i++)if(at(p,starts[i]))request=true;
    if(!request||!chat_ascii_word_match(p,"story"))return false;
    const char *story=find(p,"story");while(story&&((story>p&&isalnum((unsigned char)story[-1]))||isalnum((unsigned char)story[5])))story=find(story+5,"story");
    if(!story)return false;
    const char *about=find(story," about ");if(!about)about=find(story," featuring ");
    if(!about)return true;
    about+=at(about," about ")?7:11;
    const char *const intents[]={" who wants to "," who needs to "," who must "," trying to "," who tries to "," sets out to "," hoping to "};
    const char *intent=NULL;size_t width=0;
    for(size_t i=0;i<sizeof(intents)/sizeof(*intents);i++){const char *x=find(about,intents[i]);if(x&&(!intent||x<intent)){intent=x;width=strlen(intents[i]);}}
    /* A trailing style qualifier belongs to the request, not protagonist. */
    const char *const tails[]={" in a few sentences"," briefly"," in English"," for children"," in simple language"," in Japanese"," with "," without "};
    const char *end=intent?intent:about+strlen(about);
    for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++){const char *x=find(about,tails[i]);if(x&&x<end)end=x;}
    s->hero=span(about,end);if(!s->hero)return false;
    if(intent&&intent==end){
        const char *goal=intent+width;for(size_t i=0;i<sizeof(en_goals)/sizeof(*en_goals);i++)if(at(goal,en_goals[i].verb)){
            s->goal=en_goals[i].goal;s->explicit_goal=true;goal+=strlen(en_goals[i].verb);
            const char *z=s->goal==N_DELIVER?find(goal," to "):NULL;
            const char *stop=z?z:goal+strlen(goal);
            for(size_t j=0;j<sizeof(tails)/sizeof(*tails);j++){const char *x=find(goal,tails[j]);if(x&&x<stop)stop=x;}
            s->theme=span(goal,stop);if(z&&stop==z)s->destination=span(z+4,NULL);
            break;
        }
        if(!s->explicit_goal)s->unsupported=true;
    }
    return true;
}
static bool parse_ja(Story *s,const char *input){
    const char *const markers[]={"物語を書いて","物語を作って","物語を生成して","物語を作成して","短編を書いて","ストーリーを書いて","お話を書いて"};
    const char *end=NULL;for(size_t i=0;i<sizeof(markers)/sizeof(*markers);i++){const char *x=strstr(input,markers[i]);if(x&&(!end||x<end))end=x;}
    if(!end)return false;
    const char *a=input;
    if(end==input){const char *body=strstr(input,"：");size_t w=3;if(!body){body=strchr(input,':');w=1;}
        if(body){a=body+w;end=a+strlen(a);}}
    const char *wa=strstr(a,"が");if(!wa||wa>=end)wa=strstr(a,"は");
    if(wa&&wa<end){
        s->hero=span(a,wa);
        const char *goal=wa+3,*wo=strstr(goal,"を");
        if(wo&&wo<end){for(size_t i=0;i<sizeof(ja_goals)/sizeof(*ja_goals);i++)if(at(wo+3,ja_goals[i].verb)){s->goal=ja_goals[i].goal;s->explicit_goal=true;s->theme=span(goal,wo);break;}
            if(!s->explicit_goal)s->unsupported=true;}
    }else{
        s->hero=span(a,end);if(s->hero){cut(s->hero,"の");cut(s->hero,"についての");cut(s->hero,"について");cut(s->hero,"が主人公の");}
    }
    return true;
}
static bool article_focus(Story *s){
    if(!s->hero||!*s->hero||strlen(s->hero)>160)return false;
    if(s->en){
        const char *named=find(s->hero," named ");if(named&&named[7])s->focus=chat_dup(named+7);
        else if(at(s->hero,"a ")||at(s->hero,"an ")){
            size_t z=at(s->hero,"a ")?2:3;
            ChatBuf b={0};cb_fmt(&b,"The %s",s->hero+z);s->focus=cb_take(&b);if(s->focus)s->focus[0]=(char)tolower((unsigned char)s->focus[0]);
        }else s->focus=chat_dup(s->hero);
        if((unsigned char)s->hero[0]<128)s->hero[0]=(char)toupper((unsigned char)s->hero[0]);
    }else s->focus=chat_dup(s->hero);
    return s->focus!=NULL;
}
static bool defaults(Story *s){
    if(!s->theme){
        const char *const en[]={"a lost map","a damaged clock","a letter","a new skill","a hidden garden","a fragile object"};
        const char *const ja[]={"失われた地図","壊れた時計","手紙","新しい技術","隠された庭","壊れやすい品物"};
        s->theme=chat_dup(s->en?en[s->goal]:ja[s->goal]);
    }
    if(s->goal==N_DELIVER&&!s->destination)s->destination=chat_dup(s->en?"the waiting recipient":"待っている受取人");
    if(!s->theme||!*s->theme||strlen(s->theme)>160)return false;
    return s->goal!=N_DELIVER||(s->destination&&*s->destination&&strlen(s->destination)<=160);
}
static const MdPlanAction domain[]={
    {0,S_CLUE,S_CLUE,0,A_LOOK},
    {S_CLUE,S_FOUND,S_FOUND,0,A_FIND},
    {S_FOUND,S_INSPECTED,S_INSPECTED,0,A_INSPECT},
    {S_INSPECTED,S_TOOLS,S_TOOLS,0,A_TOOLS},
    {S_INSPECTED|S_TOOLS,S_REPAIRED,S_REPAIRED,0,A_REPAIR},
    {S_REPAIRED,S_VERIFIED,S_VERIFIED,0,A_VERIFY},
    {0,S_ROUTE,S_ROUTE,0,A_ROUTE},
    {S_ROUTE,S_ARRIVED,S_ARRIVED,0,A_GO},
    {S_FOUND|S_ARRIVED,S_DELIVERED,S_DELIVERED,0,A_DELIVER},
    {S_CLUE,S_GUIDE,S_GUIDE,0,A_ASK},
    {S_GUIDE,S_LEARNED,S_LEARNED,0,A_STUDY},
    {S_ARRIVED|S_FOUND,S_RECORDED,S_RECORDED,0,A_RECORD},
    {S_INSPECTED|S_GUIDE,S_PROTECTED,S_PROTECTED,S_RISK,A_PROTECT},
    {S_PROTECTED,S_VERIFIED,S_VERIFIED,0,A_RECHECK}
};
static const char *goal_phrase(const Story *s){
    static const char *const en[]={"find","repair","deliver","learn","explore","protect"};
    static const char *const ja[]={"見つけ","修理し","届け","学び","探索し","守り"};return s->en?en[s->goal]:ja[s->goal];
}
static const char *definite(const char *target,ChatBuf *b){
    if(at(target,"a ")||at(target,"an ")){cb_fmt(b,"the %s",target+(at(target,"a ")?2:3));return b->s;}return target;
}
static bool realize_step(const Knowledge *k,ChatBuf *b,const Story *s,Act act,size_t step){
    /* Action-to-semantic-role mappings. Multiple plans reuse the same
       meanings; inflection is the standard language module. */
    const char *verb=NULL,*theme=NULL,*dest=NULL;ChatBuf scratch={0};
    const char *object=s->en?definite(s->theme,&scratch):s->theme;
    switch(act){
    case A_LOOK:verb="find";theme=s->en?"a clue":"手掛かり";break;
    case A_FIND:verb="find";theme=object;break;
    case A_INSPECT:verb="check";theme=object;break;
    case A_TOOLS:verb="find";theme=s->en?"the necessary tools":"必要な工具";break;
    case A_REPAIR:verb="repair";theme=object;break;
    case A_VERIFY:verb="check";theme=s->en?"the result of the repair":"修理結果";break;
    case A_ROUTE:verb="check";theme=s->en?"the route":"経路";break;
    case A_GO:verb="go";dest=s->goal==N_DELIVER?s->destination:s->goal==N_EXPLORE?object:s->en?"the destination":"目的地";break;
    case A_DELIVER:verb="deliver";theme=object;dest=s->destination;break;
    case A_ASK:verb="ask";theme=s->en?"a question":"質問";dest=s->en?"a guide":"案内人";break;
    case A_STUDY:verb="learn";theme=object;break;
    case A_RECORD:verb="record";theme=s->en?"the discovery":"発見した内容";break;
    case A_PROTECT:verb="protect";theme=object;break;
    case A_RECHECK:verb="check";theme=s->en?"the safety of the object":"品物の安全";break;
    }
    EventFrame f={0};f.predicate=(char*)verb;f.tense=EV_PAST;f.ask=-2;
    f.role[EV_AGENT]=(!s->en&&step>0)?NULL:s->focus;f.role[EV_THEME]=(char*)theme;f.role[EV_DEST]=(char*)dest;
    /* Discourse links only represent the ordered plan; they do not invent
       empirical causality. Pronouns are avoided if gender is unknown. */
    if(step)cb_add(b,s->en?(s->brief?" ":"\n\n"):(s->brief?"":"\n\n"));
    else cb_add(b,s->en?"\n\n":"\n\n");
    if(step==0)cb_add(b,s->en?"First, ":"まず、");
    else if(act==A_VERIFY||act==A_RECORD||act==A_RECHECK||act==A_DELIVER)cb_add(b,s->en?"Finally, ":"最後に、");
    else if(act==A_REPAIR||act==A_PROTECT||act==A_STUDY)cb_add(b,s->en?"With that preparation, ":"準備が整うと、");
    else cb_add(b,s->en?"Then, ":"次に、");
    bool ok=event_realize(b,k,&f,s->en);free(scratch.s);return ok&&!b->failed;
}
bool narrative_text(const Knowledge *k,const char *input,bool *handled,bool *unsupported,Evidence *e){
    *handled=false;*unsupported=false;Story s={0};s.en=chat_is_english(input);
    if(!(s.en?parse_en(&s,input):parse_ja(&s,input))){story_free(&s);return true;}
    *handled=true;
    /* Unsupported output constraints must not be silently treated as
       fulfilled. The independent request module handles other artifacts. */
    const char *const constraints[]={"exactly ","at least ","less than ","more than ","without "," with ","must include","must contain"," in Japanese"," in English","以内","以上","以下","文字","語で","英語で","必ず","禁止","含めて"};
    s.unsupported|=any(input,constraints,sizeof(constraints)/sizeof(*constraints));
    const char *const brief[]={"short story","brief","短編","短い物語","簡潔"};s.brief=any(input,brief,5);
    if(s.unsupported){*unsupported=true;story_free(&s);return true;}
    if(!article_focus(&s)||!defaults(&s)){story_free(&s);return true;}
    uint64_t initial=0,goal=0,forbid=0;
    switch(s.goal){
    case N_FIND:goal=S_FOUND;break;
    case N_REPAIR:initial=S_FOUND;goal=S_VERIFIED;break;
    case N_DELIVER:initial=S_FOUND;goal=S_DELIVERED;break;
    case N_LEARN:goal=S_LEARNED;break;
    case N_EXPLORE:goal=S_RECORDED;break;
    case N_PROTECT:initial=S_FOUND|S_RISK;goal=S_PROTECTED|S_VERIFIED;forbid=S_RISK;break;
    }
    MdPlanPath plan={0};if(!plan_solve(initial,goal,forbid,domain,sizeof(domain)/sizeof(*domain),&plan)){story_free(&s);return false;}
    if(!plan.found){story_free(&s);return true;}
    ChatBuf b={0};
    if(s.en){cb_fmt(&b,"%s wanted to %s %s",s.hero,goal_phrase(&s),s.theme);if(s.goal==N_DELIVER)cb_fmt(&b," to %s",s.destination);cb_add(&b,".");}
    else{cb_fmt(&b,"%sには、%sを%sたいという思いがあった。",s.hero,s.theme,goal_phrase(&s));}
    bool ok=true;for(size_t i=0;i<plan.count&&ok;i++)ok=realize_step(k,&b,&s,(Act)plan.actions[i],i);
    if(ok&&!s.en)cb_add(&b,"\n\nこうして、最初に抱いていた目的を達成した。");
    char *result=cb_take(&b);
    if(ok&&result&&*result){ChatBuf source={0};cb_fmt(&source,"%s\nFictional state plan:",input);for(size_t i=0;i<plan.count;i++)cb_fmt(&source," %llu --%u--> %llu;",(unsigned long long)plan.states[i],plan.actions[i],(unsigned long long)plan.states[i+1]);char *doc=cb_take(&source);
        ok=doc&&strlen(doc)<=CHAT_TEXT_MAX&&evidence_add(e,result,"創作・状態遷移計画による文章生成",doc,"narrative-planner-v1");free(doc);}
    else ok=false;
    free(result);story_free(&s);return ok;
}
