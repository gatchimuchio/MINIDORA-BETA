/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static const char *find(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool any(const char *s,const char *const *v,size_t n){for(size_t i=0;i<n;i++)if(find(s,v[i]))return true;return false;}
static bool head(const char *s,const char *const *v,size_t n){for(size_t i=0;i<n;i++)if(at(s,v[i]))return true;return false;}
/* One outer-action grammar is shared by single-unit compilation and
 * workflow segmentation. Operands, quoted text and source payloads
 * remain exactly as supplied. Classes distinguish an operation from
 * a content-bearing authoring/memory shell that can contain other verbs. */
typedef enum {RA_NONE,RA_QUERY,RA_COMPUTE,RA_RETRIEVE,RA_READ,RA_AUTHOR,RA_EDIT,RA_STATE} RequestAction;
typedef struct {const char *head,*gerund;RequestAction kind;} ActionWord;
static const ActionWord actions[]={
    {"calculate","calculating",RA_COMPUTE},{"compute","computing",RA_COMPUTE},{"convert","converting",RA_COMPUTE},{"evaluate","evaluating",RA_COMPUTE},
    {"explain","explaining",RA_READ},{"describe","describing",RA_READ},{"compare","comparing",RA_READ},{"define","defining",RA_READ},{"list","listing",RA_READ},{"check","checking",RA_READ},{"verify","verifying",RA_READ},
    {"find","finding",RA_RETRIEVE},{"search","searching",RA_RETRIEVE},{"look up","looking up",RA_RETRIEVE},
    {"write","writing",RA_AUTHOR},{"draft","drafting",RA_AUTHOR},{"compose","composing",RA_AUTHOR},{"prepare","preparing",RA_AUTHOR},{"generate","generating",RA_AUTHOR},{"create","creating",RA_AUTHOR},{"produce","producing",RA_AUTHOR},
    {"summarize","summarizing",RA_EDIT},{"paraphrase","paraphrasing",RA_EDIT},{"rephrase","rephrasing",RA_EDIT},{"rewrite","rewriting",RA_EDIT},{"turn","turning",RA_EDIT},{"format","formatting",RA_EDIT},{"organize","organizing",RA_EDIT},{"revise","revising",RA_EDIT},{"edit","editing",RA_EDIT},
    {"show","showing",RA_STATE},{"save","saving",RA_STATE},{"select","selecting",RA_STATE},{"open","opening",RA_STATE},{"restore","restoring",RA_STATE},{"delete","deleting",RA_STATE},{"remember","remembering",RA_STATE},{"forget","forgetting",RA_STATE},
    {"tell me",NULL,RA_QUERY},{"give me",NULL,RA_QUERY}
};
static const struct {const char *suffix;RequestAction kind;} ja_actions[]={
    {"計算して",RA_COMPUTE},{"換算して",RA_COMPUTE},{"教えて",RA_READ},{"説明して",RA_READ},{"比較して",RA_READ},{"確認して",RA_READ},{"列挙して",RA_READ},{"調べて",RA_RETRIEVE},{"検索して",RA_RETRIEVE},
    {"書いて",RA_AUTHOR},{"作成して",RA_AUTHOR},{"作って",RA_AUTHOR},{"執筆して",RA_AUTHOR},{"生成して",RA_AUTHOR},{"起草して",RA_AUTHOR},
    {"要約して",RA_EDIT},{"言い換えて",RA_EDIT},{"にして",RA_EDIT},{"修正して",RA_EDIT},{"書き直して",RA_EDIT},{"まとめて",RA_EDIT},
    {"表示して",RA_STATE},{"保存して",RA_STATE},{"選択して",RA_STATE},{"復元して",RA_STATE},{"覚えて",RA_STATE},{"忘れて",RA_STATE}
};
static const char *polite(const char *s){
    const char *const p[]={"please ","could you ","can you ","would you ","will you ","would you please ","i would like you to ","i'd like you to ","i need you to ","i want you to ","would it be possible for you to ","would it be possible to ","i would appreciate it if you could ","i'd appreciate it if you could ","could you help me ","can you help me "};
    for(unsigned pass=0;pass<4;pass++){
        bool changed=false;for(size_t i=0;i<sizeof p/sizeof *p;i++)if(at(s,p[i])){s+=strlen(p[i]);changed=true;break;}
        if(!changed)break;
    }
    return s;
}
static void finish(char *s){
    size_t n=strlen(s);
    while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='!'||s[n-1]=='?'||s[n-1]==';'))s[--n]=0;
    if(n>=3&&(!strcmp(s+n-3,"。")||!strcmp(s+n-3,"！")||!strcmp(s+n-3,"？")||!strcmp(s+n-3,"；")))s[n-3]=0;
}
static bool word_head(const char *s,const char *p){
    size_t n=strlen(p);return at(s,p)&&isspace((unsigned char)s[n])&&s[n+1];
}
static const ActionWord *english_action(const char *s,bool gerund){
    for(size_t i=0;i<sizeof actions/sizeof *actions;i++){
        const char *v=gerund?actions[i].gerund:actions[i].head;
        if(v&&word_head(s,v))return &actions[i];
    }return NULL;
}
static const char *wh_head(const char *s){
    const char *const heads[]={"what ","who ","where ","when ","why ","which ","how ","is ","are ","was ","were ","did ","does ","do "};
    for(size_t i=0;i<sizeof heads/sizeof *heads;i++)if(at(s,heads[i]))return heads[i];
    return NULL;
}
static const char *ja_politeness[]={"もらえませんか","いただけませんか","もらえますか","いただけますか","もらえるかな","いただきたい","もらいたい","ほしいです","くださいませんか","ください","いただける","もらえる","ほしい","下さい"};
static RequestAction ja_end_action(const char *s,size_t n,size_t *plain){
    while(n&&((unsigned char)s[n-1]<128&&(isspace((unsigned char)s[n-1])||strchr(".!?;",s[n-1]))))n--;
    while(n>=3&&(!memcmp(s+n-3,"。",3)||!memcmp(s+n-3,"？",3)||!memcmp(s+n-3,"！",3)||!memcmp(s+n-3,"；",3)))n-=3;
    size_t a=n;
    for(size_t j=0;j<sizeof ja_politeness/sizeof *ja_politeness;j++){
        size_t q=strlen(ja_politeness[j]);if(a>=q&&!memcmp(s+a-q,ja_politeness[j],q)){a-=q;break;}
    }
    for(size_t j=0;j<sizeof ja_actions/sizeof *ja_actions;j++){
        size_t q=strlen(ja_actions[j].suffix);if(a>q&&!memcmp(s+a-q,ja_actions[j].suffix,q)){
            if(plain)*plain=a;
            return ja_actions[j].kind;
        }
    }
    return RA_NONE;
}
/* Nominal requests license composition only if the object is a named
 * authored artifact. "I need a motor" is not a request to write prose,
 * and the original operand is copied byte-for-byte. */
static const char *nominal_author(const char *s){
    const char *const shells[]={"i would like ","i'd like ","i need ","i want ","could i have ","can i have ","may i have ","could i get ","can i get "};
    const char *body=NULL;for(size_t j=0;j<sizeof shells/sizeof *shells;j++)if(at(s,shells[j])){body=s+strlen(shells[j]);break;}
    if(!body)return NULL;
    const char *a=body;
    if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;else if(at(a,"some "))a+=5;else if(isdigit((unsigned char)*a)){while(isdigit((unsigned char)*a))a++;if(*a!=' ')return NULL;a++;}
    else return NULL;
    for(unsigned j=0;j<3;j++){
        if(at(a,"short "))a+=6;else if(at(a,"brief "))a+=6;else if(at(a,"creative "))a+=9;else if(at(a,"original "))a+=9;else if(at(a,"sample "))a+=7;else break;
    }
    const char *const genres[]={"sentence","sentences","paragraph","paragraphs","article","report","overview","guide","essay","explanation","poem","story","dialogue","conversation","plan","proposal","message","email","letter","passage","text"};
    for(size_t j=0;j<sizeof genres/sizeof *genres;j++){
        size_t n=strlen(genres[j]);if(at(a,genres[j])&&(!a[n]||isspace((unsigned char)a[n])||strchr(".!?:",a[n])))return body;
    }
    return NULL;
}
/* Nominal Japanese polite authoring/explanation request: no payload is
 * scanned or rewritten. A simple topic prefix remains byte-identical. */
static bool japanese_nominal(const char *s,char **out){
    *out=NULL;size_t n=strlen(s);
    if(strpbrk(s,"\r\n:\";")||find(s,"：")||find(s,"「")||find(s,"『")||find(s,"、"))return true;
    while(n>=3&&(!memcmp(s+n-3,"。",3)||!memcmp(s+n-3,"？",3)||!memcmp(s+n-3,"！",3)))n-=3;
    const struct {const char *tail,*render;} forms[]={
        {"について説明をお願いします","について説明して"},{"についての説明をお願いします","について説明して"},{"の説明をお願いします","について説明して"},
        {"について解説をお願いします","について解説して"},{"についての解説をお願いします","について解説して"},
        {"についての記事をお願いします","についての記事を書いて"},{"についての報告書をお願いします","についての報告書を書いて"},
        {"についての文章をお願いします","について文章を書いて"},{"についての例文をお願いします","について例文を書いて"},
        {"の比較をお願いします","を比較して"},{"の定義をお願いします","とは何ですか"}};
    for(size_t j=0;j<sizeof forms/sizeof *forms;j++){
        size_t z=strlen(forms[j].tail);if(n<=z||memcmp(s+n-z,forms[j].tail,z))continue;
        ChatBuf b={0};if(!cb_addn(&b,s,n-z)||!cb_add(&b,forms[j].render)){free(b.s);return false;}
        *out=cb_take(&b);return *out!=NULL;
    }
    return true;
}
static RequestAction strict_action(const char *s){
    const char *a=polite(s);
    if(nominal_author(a))return RA_AUTHOR;
    if(content_question_mode(a,NULL,NULL,NULL)!=CONTENT_NONE)return RA_READ;
    bool previous=false;if(revision_scope(a,&previous)==REV_LITERAL)return RA_EDIT;
    const char *const draft_controls[]={"下書きを保存：","下書きを保存:","下書きを選択：","下書きを選択:","下書きを表示：","下書きを表示:","下書きを復元：","下書きを復元:","下書きを削除：","下書きを削除:"};
    if(head(a,draft_controls,sizeof draft_controls/sizeof *draft_controls))return RA_STATE;
    NamedReferenceRequest named=named_reference_parse(a);
    if(named.kind!=NR_NONE)return named.kind==NR_ASK||named.kind==NR_SHOW?RA_READ:RA_STATE;
    ReferenceRequest reference=reference_parse(a);
    if(reference.kind!=REF_NONE)return reference.kind==REF_SET||reference.kind==REF_CLEAR||reference.kind==REF_SHOW?RA_STATE:reference.kind==REF_ASK||reference.kind==REF_FIND?RA_READ:RA_EDIT;
    const ActionWord *v=english_action(a,false);
    if(v)return v->kind;
    if(at(s,"would you mind ")){v=english_action(s+15,true);if(v)return v->kind;}
    if(wh_head(a)||at(a,"i would like to know ")||at(a,"i'd like to know "))return RA_QUERY;
    RequestAction k=ja_end_action(a,strlen(a),NULL);if(k)return k;
    size_t n=strlen(a);if(n>=3&&!memcmp(a+n-3,"？",3))return RA_QUERY;
    return RA_NONE;
}
static bool action(const char *s){
    if(strict_action(s)!=RA_NONE)return true;
    const char *const ja[]={"計算して","換算して","教えて","説明して","調べて","比較して","書いて","作成して","作って","要約して","言い換えて","にして","表示して","修正して","確認して","検索して","保存して","選択して","復元して","？"};
    return any(s,ja,sizeof ja/sizeof *ja)||strchr(s,'?')!=NULL;
}
/* Only a grammatically licensed request wrapper is removed, never
 * a first-person assertion, negation or a statement inside a payload.
 * For indirect wh-questions, a terminal copula can move to its
 * interrogative position when the entire target span is retained. */
static bool indirect_question(const char *s,char **out){
    *out=NULL;const char *const wrappers[]={"tell me ","i would like to know ","i'd like to know ","i want to know ","i need to know "};
    const char *a=NULL;for(size_t i=0;i<sizeof wrappers/sizeof *wrappers;i++)if(at(s,wrappers[i])){a=s+strlen(wrappers[i]);break;}
    if(!a)return true;
    const char *wh=wh_head(a);if(!wh||!(at(a,"what ")||at(a,"who ")||at(a,"where ")||at(a,"when ")))return true;
    char *raw=chat_trim(a+strlen(wh));if(!raw)return false;finish(raw);
    size_t n=strlen(raw);const char *const copula[]={" is"," are"," was"," were"};
    for(size_t i=0;i<sizeof copula/sizeof *copula;i++){
        size_t z=strlen(copula[i]);if(n<=z||!at(raw+n-z,copula[i]))continue;
        raw[n-z]=0;
        /* The operand is a nominal phrase, not a nested quoted
           proposition or a separate control clause. */
        const char *const bad[]={" and "," or "," that "," which "," who "," because "," if "," not "," must "," may "," might "," should "," will "," is "," are "," was "," were "};
        if(strpbrk(raw,"\r\n;:\"?!.,")||any(raw,bad,sizeof bad/sizeof *bad))break;
        ChatBuf b={0};cb_fmt(&b,"%s%s %s?",wh,copula[i]+1,raw);*out=cb_take(&b);free(raw);return *out!=NULL;
    }free(raw);return true;
}
bool request_surface_compile(const Knowledge *k,const char *input,char **surface){
    (void)k;*surface=NULL;
    if(!input||!*input||strlen(input)>CHAT_INPUT_MAX)return true;
    if(content_question_mode(input,NULL,NULL,NULL)!=CONTENT_NONE)return true;
    if(!doc_question_surface(input,surface))return false;
    if(*surface)return true;
    const char *a=polite(input);const ActionWord *v=english_action(a,false);
    const char *nominal=nominal_author(a);
    if(nominal){ChatBuf b={0};cb_fmt(&b,"write %s",nominal);*surface=cb_take(&b);return *surface!=NULL;}
    if(!chat_is_english(input)){if(!japanese_nominal(input,surface))return false;if(*surface)return true;}
    if(at(input,"would you mind ")){
        const char *body=input+15;v=english_action(body,true);
        if(v&&v->kind!=RA_STATE){ChatBuf b={0};cb_fmt(&b,"%s%s",v->head,body+strlen(v->gerund));*surface=cb_take(&b);return *surface!=NULL;}
        return true;
    }
    /* Strip positive request wrappers only from a licensed action.
       The prefix is the only edited span, even for a literal payload. */
    char *indirect=NULL;
    if(!indirect_question(a,&indirect))return false;
    if(indirect){*surface=indirect;return true;}
    if(a!=input&&v&&v->kind!=RA_STATE){
        /* Keep plain "please" alone where legacy semantics already
           depend on it; stacked or indirect wrappers use one surface. */
        if(a!=input+7||!at(input,"please ")){
            *surface=chat_dup(a);return *surface!=NULL;
        }
    }
    /* Japanese polite suffix is rewritten only for a single, outer
       command and never through a colon or quoted source boundary. */
    if(!chat_is_english(input)&&!strpbrk(input,"\r\n:\"")&&!chat_contains(input,"：")&&!chat_contains(input,"「")&&!chat_contains(input,"『")&&!chat_contains(input,"、")){
        size_t plain=0;RequestAction kind=ja_end_action(input,strlen(input),&plain);
        if(kind&&kind!=RA_STATE){
            const char *tail=input+plain;
            const char *stop=find(input,"。");if(stop&&stop<tail)return true;
            for(size_t j=0;j<sizeof ja_politeness/sizeof *ja_politeness;j++)if(at(tail,ja_politeness[j])){
                *surface=chat_slice(input,plain);return *surface!=NULL;
            }
        }
    }
    return true;
}
void task_free(TaskPlan *p){for(size_t i=0;i<p->n;i++)free(p->steps[i].request);contract_free(&p->aggregate);contract_free(&p->each);*p=(TaskPlan){0};}
static TaskMask preceding(size_t n){return n?(UINT32_C(1)<<n)-1:0;}
bool task_selection_mask(const TaskSelection *s,size_t available,TaskMask *out){
    *out=0;if(!s||!s->handled||!s->valid||available>TASK_MAX)return false;
    TaskMask allowed=preceding(available),mask=s->all?allowed:s->mask;
    if(!mask||(mask&~allowed))return false;
    *out=mask;return true;
}
/* A reference is an exact source operand, not a search for a number
 * anywhere in the request. Explicit names/numbers are kept as coordinates. */
bool task_selection(const char *scope,TaskSelection *out){
    *out=(TaskSelection){0};char *s=chat_trim(scope);if(!s)return false;finish(s);
    const char *const all[]={"all results","all step results","all previous step results","all preceding results","all workflow results","全工程の結果","全ての工程結果","すべての工程の結果","全工程結果"};
    for(size_t i=0;i<sizeof all/sizeof *all;i++)if(chat_equal(s,all[i])){
        out->handled=out->valid=out->all=true;free(s);return true;
    }
    const char *a=s;
    bool ja=false;
    const char *const pre[]={"the results of steps ","results of steps ","the result of step ","result of step ","the results of step ","results of step ","the step ","steps ","step "};
    size_t i=0;for(;i<sizeof pre/sizeof *pre;i++)if(at(a,pre[i])){a+=strlen(pre[i]);break;}
    if(i==sizeof pre/sizeof *pre){
        if(at(a,"第")){a+=strlen("第");ja=true;}
        else if(at(a,"工程")){a+=strlen("工程");ja=true;}
        else {free(s);return true;}
    }
    out->handled=out->valid=true;
    for(;;){
        unsigned n=0;const char *begin=a;
        while(isdigit((unsigned char)*a)){if(n>TASK_MAX){out->valid=false;break;}n=n*10u+(unsigned)(*a++-'0');}
        if(!out->valid||a==begin||!n||n>TASK_MAX){out->valid=false;break;}
        TaskMask bit=UINT32_C(1)<<(n-1);
        if(out->mask&bit){out->valid=false;break;}out->mask|=bit;
        if(ja&&at(a,"工程"))a+=strlen("工程");
        if(ja&&at(a,"の結果"))a+=strlen("の結果");
        while(isspace((unsigned char)*a))a++;
        if(!*a||(ja&&(chat_equal(a,"の結果")||chat_equal(a,"結果")))||(!ja&&(chat_equal(a,"result")||chat_equal(a,"results"))))break;
        if(ja&&(at(a,"と")||at(a,"、")||at(a,"および"))){
            a+=at(a,"と")?strlen("と"):at(a,"、")?strlen("、"):strlen("および");
            if(at(a,"第"))a+=strlen("第");
            if(at(a,"工程"))a+=strlen("工程");
        }else if(!ja&&(at(a,"and ")||*a==',')){
            a+=*a==','?1:4;while(isspace((unsigned char)*a))a++;
            if(at(a,"and "))a+=4;
            if(at(a,"step "))a+=5;
        }else {out->valid=false;break;}
    }
    free(s);return true;
}
static const char *transition(const char *s,bool *dependent){
    const char *const next[]={"then, ","then ","next, ","next ","after that, ","after that ","finally, ","finally ","続けて、","続けて","次に、","次に","その後、","その後","そのうえで、","その上で、","最後に、","最後に"};
    const char *const separate[]={"separately, ","separately ","independently, ","independently ","also, ","also ","別件として、","別件として","独立に、","別途、"};
    for(size_t i=0;i<sizeof(next)/sizeof(*next);i++)if(at(s,next[i])){*dependent=true;return s+strlen(next[i]);}
    for(size_t i=0;i<sizeof(separate)/sizeof(*separate);i++)if(at(s,separate[i])){*dependent=false;return s+strlen(separate[i]);}
    return NULL;
}
/* A conditional action can depend only on an explicitly numbered,
 * already observed workflow state. This is not a guess about an external
 * proposition, and "otherwise" inverts the same guard, not the outcome
 * of the guarded action. */
static bool guard_start(const char *s){
    return at(s,"if step ")||at(s,"otherwise, ")||at(s,"otherwise ")||at(s,"そうでなければ、")||at(s,"それ以外なら、")||(at(s,"工程")&&find(s,"が"));
}
static const char *guarded_transition(const char *s,const TaskPlan *p,TaskGuard *g){
    *g=(TaskGuard){0};
    const char *const alternatives[]={"otherwise, ","otherwise ","そうでなければ、","それ以外なら、"};
    for(size_t i=0;i<sizeof alternatives/sizeof *alternatives;i++)if(at(s,alternatives[i])){
        if(!p->n||!p->steps[p->n-1].guard.active||p->steps[p->n-1].guard.alternative)return NULL;
        *g=p->steps[p->n-1].guard;g->negative=!g->negative;g->alternative=true;
        return s+strlen(alternatives[i]);
    }
    bool ja=at(s,"工程");const char *a=NULL;
    if(ja)a=s+strlen("工程");else if(at(s,"if step "))a=s+8;else return NULL;
    unsigned n=0;const char *begin=a;
    while(isdigit((unsigned char)*a)){if(n>TASK_MAX)return NULL;n=n*10u+(unsigned)(*a++-'0');}
    if(a==begin||!n||n>p->n)return NULL;
    static const struct {const char *text;TaskState state;bool negative;} en[]={
        {" is resolved, ",TASK_DONE,false},{" succeeds, ",TASK_DONE,false},{" is completed, ",TASK_DONE,false},
        {" is unresolved, ",TASK_UNRESOLVED,false},{" is blocked, ",TASK_BLOCKED,false},
        {" is not resolved, ",TASK_DONE,true},{" is not applicable, ",TASK_NOT_APPLICABLE,false}
    };
    static const struct {const char *text;TaskState state;bool negative;} jp[]={
        {"が確定したら、",TASK_DONE,false},{"が確定なら、",TASK_DONE,false},{"が未確定なら、",TASK_UNRESOLVED,false},
        {"が依存関係で停止したら、",TASK_BLOCKED,false},{"が確定していなければ、",TASK_DONE,true},{"が非該当なら、",TASK_NOT_APPLICABLE,false}
    };
    if(ja){
        for(size_t i=0;i<sizeof jp/sizeof *jp;i++)if(at(a,jp[i].text)){
            *g=(TaskGuard){.index=n-1,.state=jp[i].state,.active=true,.negative=jp[i].negative};return a+strlen(jp[i].text);
        }
    }else for(size_t i=0;i<sizeof en/sizeof *en;i++)if(at(a,en[i].text)){
        *g=(TaskGuard){.index=n-1,.state=en[i].state,.active=true,.negative=en[i].negative};return a+strlen(en[i].text);
    }
    return NULL;
}

static const char *first_action(const char *s){
    const char *const pre[]={"first, ","first ","まず、","まず","最初に、","最初に"};
    for(size_t i=0;i<sizeof pre/sizeof *pre;i++)if(at(s,pre[i]))return s+strlen(pre[i]);
    return s;
}
static bool narrative_request(const char *s){
    const char *const stories[]={"write a story","write a short story","write a scene","write a novel","compose a story","物語","小説","短編"};
    return strict_action(s)==RA_AUTHOR&&any(s,stories,sizeof stories/sizeof *stories);
}
/* The quote-aware scanner has the same delimiter ownership as the
 * ordinary sentence splitter, with no splitting inside literal payloads. */
static size_t opening(const char *s,const char **close){
    const char *const opens[]={"\x60\x60\x60","「","『","（","(","\"","“","‘","【"};
    const char *const ends[]={"\x60\x60\x60","」","』","）",")","\"","”","’","】"};
    for(size_t i=0;i<sizeof opens/sizeof *opens;i++)if(at(s,opens[i])){*close=ends[i];return strlen(opens[i]);}
    return 0;
}
static bool control_payload(const char *s){
    const char *stack[16];size_t depth=0;
    for(const char *p=s;*p;){
        if(depth&&at(p,stack[depth-1])){p+=strlen(stack[--depth]);continue;}
        const char *close=NULL;size_t w=opening(p,&close);
        if(w){if(depth==16)return true;stack[depth++]=close;p+=w;continue;}
        if(!depth&&(*p==':'||at(p,"：")))return true;
        p++;
    }
    return depth!=0;
}
/* Only a recognized source/operand shell licenses a data region. No
 * untrusted source content is reinterpreted as a later user operation. */
static bool source_payload_shell(const char *s,bool *local){
    ArtifactPlan art={0};ContentRequest content={0};
    ReferenceRequest reference=reference_parse(s);
    NamedReferenceRequest named=named_reference_parse(s);
    bool ok=artifact_plan(s,&art)&&content_request(s,&content);
    *local=(named.valid&&(named.kind==NR_SET||named.kind==NR_UPDATE||named.kind==NR_ASK))||
        (reference.kind==REF_SET||reference.kind==REF_ASK||reference.kind==REF_FIND)||
        passage_header(s)||content.mode==CONTENT_READ_EACH||content.mode==CONTENT_READ_COMMON||(content.handled&&content.valid&&content.count==1&&content.sources[0].owner==CS_INLINE)||
        (art.handled&&art.valid&&art.owner==ART_INLINE);
    artifact_free(&art);content_request_free(&content);
    if(ok&&!*local){
        Knowledge empty={0};RequestPlan request={0};
        ok=request_parse(&empty,s,&request);
        *local=ok&&request.handled&&request.source&&*request.source&&(request.kind==R_SOURCE_SUMMARY||request.kind==R_SOURCE_REWRITE);
        request_free(&request);
    }
    return ok;
}
/* A fenced source closes only at a dedicated delimiter line. An
 * inline sequence of backticks in the data cannot authorize a later
 * operation, even when the following words resemble an action. */
static const char *fence_close(const char *body){
    const char *line=body;
    while(*line){
        if(at(line,"\x60\x60\x60")){
            const char *tail=line+3;while(*tail==' '||*tail=='\t')tail++;
            if(!*tail||*tail=='\n'||(*tail=='\r'&&(!tail[1]||tail[1]=='\n')))return line;
        }
        const char *next=strchr(line,'\n');if(!next)break;line=next+1;
    }
    return NULL;
}
/* An unbounded colon payload belongs to its original single operation.
 * Only a completely quoted payload, in an already recognized local-source
 * shell, can admit a following OUTSIDE clause. The delimiters are framing,
 * not content. This is a parse-only admission check; no unit is executed. */
static bool bounded_payload(const char *s,char **surface,bool *owned){
    *surface=NULL;*owned=false;
    const char *stack[16],*colon=NULL;size_t depth=0,width=0;
    for(const char *p=s;*p;){
        if(depth&&at(p,stack[depth-1])){p+=strlen(stack[--depth]);continue;}
        const char *end=NULL;size_t w=opening(p,&end);
        if(w){if(depth==16)return true;stack[depth++]=end;p+=w;continue;}
        if(!depth&&(*p==':'||at(p,"："))){colon=p;width=*p==':'?1u:3u;break;}
        p++;
    }
    if(!colon)return true;
    const char *a=colon+width;while(isspace((unsigned char)*a))a++;
    const char *close=NULL;size_t w=opening(a,&close);
    if(!w||at(a,"(")||at(a,"（"))return true;
    bool fenced=at(a,"\x60\x60\x60");
    a+=w;
    if(fenced){if(*a=='\r')a++;if(*a!='\n')return true;a++;}
    depth=1;stack[0]=close;const char *z=NULL;
    if(fenced){
        z=fence_close(a);if(!z)return true;
        for(const char *p=z+3;*p;){
            if(isspace((unsigned char)*p)||strchr(".!?;",*p)){p++;continue;}
            if(at(p,"。")||at(p,"！")||at(p,"？")||at(p,"；")){p+=3;continue;}
            return true;
        }
    }
    for(const char *p=a;!fenced&&*p;){
        if(*p=='\\'&&p[1]&&at(stack[depth-1],"\"")){p+=2;continue;}
        if(at(p,stack[depth-1])){size_t len=strlen(stack[depth-1]);if(!--depth){z=p;p+=len;while(*p){
                    if(isspace((unsigned char)*p)||strchr(".!?;",*p)){p++;continue;}
                    if(at(p,"。")||at(p,"！")||at(p,"？")||at(p,"；")){p+=3;continue;}
                    return true;
                }break;}p+=len;continue;}
        const char *end=NULL;size_t len=opening(p,&end);if(len){if(depth==16)return true;stack[depth++]=end;p+=len;}else p++;
    }
    if(!z||z==a)return true;
    ChatBuf b={0};bool ok=cb_addn(&b,s,(size_t)(colon+width-s))&&cb_add(&b," ")&&cb_addn(&b,a,(size_t)(z-a));
    char *v=ok?cb_take(&b):NULL;free(b.s);if(!v)return false;
    bool local=false;ok=source_payload_shell(v,&local);
    if(ok&&local){*surface=v;*owned=true;}else free(v);
    return ok;
}
/* A source wrapper is only recognized when the whole outer part is
 * accounted for. A colon inside an ordinary quotation is not a payload. */
static bool bounded_parts(char *const *parts,size_t n,bool *valid){
    *valid=true;
    for(size_t i=0;i<n;i++)if(control_payload(parts[i])){
        bool dep=false;const char *s=transition(parts[i],&dep);
        if(!s)s=first_action(parts[i]);
        char *candidate=NULL;bool owned=false;
        bool ok=bounded_payload(s,&candidate,&owned);free(candidate);
        if(!ok)return false;
        if(!owned){*valid=false;return true;}
    }
    return true;
}
/* References in the control clause (not inside quoted/source operands)
 * bind an implicit read to the immediately preceding accepted owner.
 * Explicit step selections and literal payloads have separate ownership. */
static bool contextual_control(const char *s){
    const char *const en[]={"it","its","they","them","their","theirs","he","she","his","her","hers","former","latter","both"};
    const char *const ja[]={"それ","その","これ","この","前者","後者","両者","同じ対象","直前"};
    const char *stack[16];size_t depth=0;
    for(const char *p=s;*p;){
        if(depth&&at(p,stack[depth-1])){p+=strlen(stack[--depth]);continue;}
        const char *close=NULL;size_t w=opening(p,&close);
        if(w){if(depth==16)return true;stack[depth++]=close;p+=w;continue;}
        if(!depth){
            if(*p==':'||at(p,"："))break;
            if(p==s||!isalnum((unsigned char)p[-1])){
                for(size_t i=0;i<sizeof en/sizeof *en;i++){
                    size_t n=strlen(en[i]);if(at(p,en[i])&&!isalnum((unsigned char)p[n])&&p[n]!='_')return true;
                }
            }
            for(size_t i=0;i<sizeof ja/sizeof *ja;i++)if(at(p,ja[i]))return true;
        }
        p++;
    }
    return false;
}
static const char *inline_transition(const char *s,const char **after,bool *dependent,bool implicit){
    static const struct {const char *mark;bool dep,retain;} m[]={
        {", and then ",true,false},{" and then ",true,false},{", then ",true,false},{" and finally ",true,false},{", finally ",true,false},
        {" and separately ",false,false},{" and independently ",false,false},{" and also ",false,false},
        {"、次に、",true,false},{"、続けて、",true,false},{"、最後に、",true,false},{"、その後、",true,false},{"、その結果を",true,true},{"、別途、",false,false}
    };
    if(narrative_request(s)&&!control_payload(s))return NULL;
    /* A complete, recognized source list owns its conjunctions: e.g.
       "compare draft named A and draft named B" is one operation. */
    bool owned_sources=false;
    if(implicit){
        ContentRequest content={0};
        if(content_request(s,&content))owned_sources=content.handled&&content.valid&&content.count>1;
        content_request_free(&content);
    }
    const char *stack[16];size_t depth=0;
    for(const char *p=s;*p;){
        if(depth&&at(p,stack[depth-1])){p+=strlen(stack[--depth]);continue;}
        if(!depth&&at(p,"\x60\x60\x60")){
            const char *body=p+3;if(*body=='\r')body++;
            if(*body!='\n')return NULL;
            const char *z=fence_close(body+1);if(!z)return NULL;p=z+3;continue;
        }
        const char *close=NULL;size_t w=opening(p,&close);
        if(w){if(depth==16)return NULL;stack[depth++]=close;p+=w;continue;}
        if(!depth&&p>s)for(size_t i=0;i<sizeof m/sizeof *m;i++)if(at(p,m[i].mark)){
            const char *tail=p+(m[i].retain?strlen("、"):strlen(m[i].mark));
            if(action(tail)){*after=tail;*dependent=m[i].dep;return p;}
        }
        if(implicit&&!owned_sources&&!depth&&p>s){
            const char *const marks[]={", and "," and ","、"};
            for(size_t j=0;j<sizeof marks/sizeof *marks;j++)if(at(p,marks[j])){
                const char *tail=p+strlen(marks[j]);RequestAction right=strict_action(tail);
                if(right==RA_NONE||at(tail,"draft named ")||at(tail,"draft version ")||at(tail,"draft of "))continue;
                char *left=chat_slice(s,(size_t)(p-s));if(!left)return NULL;
                RequestAction lk=strict_action(left);
                bool safe=(lk==RA_COMPUTE||lk==RA_RETRIEVE||lk==RA_READ||lk==RA_QUERY)&&
                    /* A second complete interrogative is an action, not another relation token. */
                    !(lk==RA_QUERY&&right==RA_QUERY&&(!wh_head(polite(left))||!head(polite(tail),(const char*[]){"what ","who ","where ","when ","why ","which ","how "},7)))&&
                    !chat_contains(left," if ")&&!chat_contains(left," whether ")&&!chat_contains(left," if:")&&!chat_contains(left,"なら")&&!chat_contains(left,"場合");
                /* A Japanese comma is a boundary only when the left
                   side ends in an independently complete operation. */
                if(j==2&&ja_end_action(left,strlen(left),NULL)==RA_NONE)safe=false;
                free(left);
                if(safe){*after=tail;*dependent=false;return p;}
            }
        }
        p++;
    }
    return NULL;
}
/* Lossless recovery of a composite request with a source operand.
 * Only explicit top-level sequencing establishes an outer boundary.
 * An unbounded final source owns ALL remaining bytes (including apparent
 * commands, punctuation and newlines). A closed quote/fence can be followed
 * by another explicit outer action. Legacy single-source inputs stay single. */
static const char *source_skip_space(const char *s){while(isspace((unsigned char)*s))s++;return s;}
static bool outer_transition(const char *tail){
    bool dep=false;const char *a=transition(tail,&dep);
    return (a&&action(a))||guard_start(tail);
}
static const char *outer_boundary(const char *p,const char **next){
    *next=NULL;
    const char *n=NULL;
    if(strchr(";\n\r.!?",*p)&&*p)n=source_skip_space(p+1);
    else if(at(p,"；")||at(p,"。")||at(p,"！")||at(p,"？")||at(p,"、"))n=source_skip_space(p+3);
    else if(at(p,", "))n=source_skip_space(p+2);
    if(n&&outer_transition(n)){*next=n;return p;}
    const char *const inline_marks[]={", and then "," and then ",", then "," and finally ",", finally "," and separately "," and independently "," and also "};
    const char *const retain[]={", and "," and ",", "," and ",", "," and "," and "," and "};
    for(size_t i=0;i<sizeof inline_marks/sizeof *inline_marks;i++)if(at(p,inline_marks[i])){
        n=p+strlen(retain[i]);if(outer_transition(n)){*next=n;return p;}
    }
    return NULL;
}
static const char *closed_payload(const char *a){
    a=source_skip_space(a);const char *stack[16],*close=NULL;size_t w=opening(a,&close);
    if(!w||at(a,"(")||at(a,"（"))return NULL;
    bool fence=at(a,"\x60\x60\x60");a+=w;
    if(fence){if(*a=='\r')a++;if(*a!='\n')return NULL;const char *z=fence_close(a+1);return z?z+3:NULL;}
    size_t depth=1;stack[0]=close;
    for(const char *p=a;*p;){
        if(*p=='\\'&&p[1]&&at(stack[depth-1],"\"")){p+=2;continue;}
        if(at(p,stack[depth-1])){p+=strlen(stack[--depth]);if(!depth)return p;continue;}
        const char *end=NULL;size_t n=opening(p,&end);
        if(n){if(depth==16)return NULL;stack[depth++]=end;p+=n;}else p++;
    }
    return NULL;
}
/* Terminal structured edits and named-draft controls have their own
 * operand grammar. They remain one operation; the planner never
 * unwraps a quoted edit selector or splits its internal edit sequence. */
static bool terminal_operation(const char *input,bool *handled){
    bool prior=false;*handled=revision_scope(input,&prior)==REV_LITERAL;
    if(*handled)return true;
    NamedDraftRequest draft={0};bool ok=named_draft_parse(input,&draft);
    *handled=ok&&draft.op!=ND_NONE&&draft.valid;
    named_draft_request_free(&draft);return ok;
}
static bool raw_part(char **parts,size_t *n,const char *a,const char *z){
    if(*n==TASK_MAX+1)return true;
    char *raw=chat_slice(a,(size_t)(z-a));char *s=raw?chat_trim(raw):NULL;free(raw);
    if(!s)return false;
    if(!*s){free(s);return true;}parts[(*n)++]=s;return true;
}
static void free_parts(char **parts,size_t n){for(size_t i=0;i<n;i++){free(parts[i]);parts[i]=NULL;}}
/* This supplementary partition is admitted only if a recognized payload
 * occurs in a multi-action sequence. It cannot weaken the ordinary
 * single-payload boundary. */
static bool source_workflow_parts(const char *input,char **parts,size_t *count,bool *terminal,bool *admitted){
    *count=0;*terminal=false;*admitted=false;
    const char *start=input,*end=input+strlen(input),*stack[16];size_t depth=0;
    bool seen_payload=false,ok=true;
    for(const char *p=input;p<end;){
        if(depth&&*p=='\\'&&p[1]&&at(stack[depth-1],"\"")){p+=2;continue;}
        if(depth&&at(p,stack[depth-1])){p+=strlen(stack[--depth]);continue;}
        const char *close=NULL;size_t w=opening(p,&close);
        if(w){if(depth==16)goto reject;stack[depth++]=close;p+=w;continue;}
        if(depth){p++;continue;}
        if(*p==':'||at(p,"：")){
            const char *body=p+(*p==':'?1:3);bool dep=false,local=false;
            const char *a=source_skip_space(start),*op=transition(a,&dep);if(!op)op=first_action(a);
            /* Parse a temporary, bounded candidate to distinguish a real
               source shell from incidental colons in arbitrary text. */
            const char *closed=closed_payload(body),*cut=NULL,*next=NULL;
            if(closed){
                const char *q=source_skip_space(closed);
                /* A newline alone can delimit the closed body. */
                if(q>closed&&outer_transition(q)){cut=closed;next=q;}
                else {
                    for(const char *v=closed;v<end&&v<=q;v++)if(outer_boundary(v,&next)){cut=v;break;}
                    if(!cut&&q==end)cut=end;
                    if(!cut&&q<end&&outer_boundary(q,&next))cut=q;
                }
            }
            const char *candidate_end=cut?cut:end;
            char *candidate=chat_slice(op,(size_t)(candidate_end-op));if(!candidate){ok=false;goto reject;}
            ok=source_payload_shell(candidate,&local);free(candidate);
            if(!ok)goto reject;
            bool operation=false;if(!local){ok=terminal_operation(op,&operation);if(!ok||!operation)goto reject;cut=NULL;next=NULL;}
            seen_payload=true;
            if(cut&&next){
                if(!raw_part(parts,count,start,cut)){ok=false;goto reject;}
                if(*count>TASK_MAX){*admitted=true;return true;}
                start=next;p=next;continue;
            }
            /* Final body is a local source, not a new parse of its prose. */
            if(!raw_part(parts,count,start,end)){ok=false;goto reject;}
            *terminal=!cut;
            *admitted=*count>1;
            if(!*admitted)goto reject;
            return true;
        }
        const char *next=NULL;
        if(p>start&&outer_boundary(p,&next)){
            const char *stop=p;if(*p=='?'||*p=='!'||*p=='.')stop=p+1;else if(at(p,"？")||at(p,"！")||at(p,"。"))stop=p+3;
            if(!raw_part(parts,count,start,stop)){ok=false;goto reject;}
            if(*count>TASK_MAX){*admitted=seen_payload;if(*admitted)return true;goto reject;}
            start=next;p=next;continue;
        }
        p++;
    }
    if(depth)goto reject;
    if(seen_payload){if(!raw_part(parts,count,start,end)){ok=false;goto reject;}*admitted=*count>1;if(*admitted)return true;}
reject:
    free_parts(parts,*count);*count=0;*terminal=false;*admitted=false;return ok;
}
static bool step_add(TaskPlan *p,const char *a,const char *z,bool dependent,TaskGuard guard,bool terminal_source){
    if(p->n==TASK_MAX){p->valid=false;return true;}
    char *raw=chat_slice(a,(size_t)(z-a)),*s=raw?chat_trim(raw):NULL;free(raw);
    if(!s)return false;
    bool owned=false;char *surface=NULL;
    if(control_payload(s)){
        bool operation=false;if(terminal_source&&!terminal_operation(s,&operation)){free(s);return false;}
        if(operation)owned=true;
        else{
            if(!bounded_payload(s,&surface,&owned)){free(s);return false;}
            if(!owned){
                bool local=false;if(terminal_source&&!source_payload_shell(s,&local)){free(s);return false;}
                if(!terminal_source||!local){p->valid=false;free(s);return true;}
                owned=true;
            }else{free(s);s=surface;}
        }
    }
    if(!action(s)){p->valid=false;free(s);return true;}
    TaskMask requires=dependent&&p->n?(UINT32_C(1)<<(p->n-1)):0;
    p->steps[p->n++]=(TaskStep){.request=s,.requires=requires,.guard=guard,.source_payload=owned};return true;
}
static bool step_constraint(TaskPlan *p,const char *part,bool *attached){
    *attached=false;if(!p->n)return true;
    TaskStep *step=&p->steps[p->n-1];OutContract before={0},after={0};ChatBuf b={0};
    bool ok=contract_parse(step->request,&before)&&cb_add(&b,step->request)&&cb_add(&b,"\n")&&cb_add(&b,part);
    if(ok)ok=contract_parse(b.s,&after);
    const char *prior=before.handled&&before.request?before.request:step->request;
    if(ok&&after.handled&&after.request&&!after.owner&&chat_equal(prior,after.request)){
        char *combined=cb_take(&b);if(!combined)ok=false;else{free(step->request);step->request=combined;*attached=true;}
    }
    free(b.s);contract_free(&before);contract_free(&after);return ok;
}

/* Explicit scope markers bind conditions to the whole output or
 * to every action's individual output. The same independent predicate
 * parser is used; an unparsed condition is retained as an open gate. */
static const char *workflow_control(const char *s,bool *each){
    static const char *const all[]={"for the whole response, ","for the entire response, ","for the whole answer, ","for the complete response, ","for the combined response, ","across all steps, ","回答全体を","応答全体を","全体の回答を","回答全体は"};
    static const char *const per[]={"for each step, ","for every step, ","for each answer, ","for every answer, ","各工程の回答を","各工程の回答は","各回答を","各回答は"};
    for(size_t i=0;i<sizeof all/sizeof *all;i++)if(at(s,all[i])){*each=false;return s+strlen(all[i]);}
    for(size_t i=0;i<sizeof per/sizeof *per;i++)if(at(s,per[i])){*each=true;return s+strlen(per[i]);}
    return NULL;
}
static bool workflow_add_control(TaskPlan *p,const char *s,bool each){
    OutContract c={0};if(!contract_controls(s,&c))return false;
    OutContract *target=each?&p->each:&p->aggregate;target->english=p->english;
    bool ok=contract_intersect(target,&c);contract_free(&c);return ok;
}
/* Selection is shared by authoring and source comparison. Explicit
 * earlier owners replace the implicit immediately-preceding dependency;
 * an edit of the active draft depends on a preceding creator in the
 * same request, not on an older unrelated document after failure. */
static bool bind_edges(TaskPlan *p){
    for(size_t i=0;i<p->n&&p->valid;i++){
        ArtifactPlan a={0};ContentRequest c={0};OutContract contract={0};char *canonical=NULL;
        bool ok=request_surface_compile(NULL,p->steps[i].request,&canonical);
        const char *raw=canonical?canonical:p->steps[i].request;
        if(ok)ok=contract_parse(raw,&contract);
        const char *control=ok&&contract.handled&&contract.request?contract.request:raw;
        if(ok)ok=artifact_plan(control,&a)&&content_request(control,&c);
        if(!ok){free(canonical);artifact_free(&a);content_request_free(&c);contract_free(&contract);return false;}
        TaskMask mask=0,optional=0;bool selected=false,prior=false,draft=false,reference=false,passage_answers=false,reference_answers=false;
        if(c.handled){
            for(size_t j=0;j<c.count;j++){
                const ContentRef *r=&c.sources[j];
                if(r->owner==CS_PREVIOUS)prior=true;
                if(r->owner==CS_DRAFT)draft=true;
                if(r->owner==CS_REFERENCE||r->owner==CS_REFERENCE_ANSWERS)reference=true;
                if(r->owner==CS_REFERENCE_ANSWERS)reference_answers=true;
                if(r->owner==CS_PASSAGE_ANSWERS)passage_answers=true;
                if(r->owner==CS_TASK){TaskMask found=0;selected=true;if(!task_selection_mask(&r->selection,i,&found))p->valid=false;mask|=found;if(r->selection.all)optional|=found;}
            }
        }else if(a.handled&&a.owner==ART_TASK){
            selected=true;if(!task_selection_mask(&a.selection,i,&mask))p->valid=false;if(a.selection.all)optional=mask;
        }else if(a.handled&&a.owner==ART_PREVIOUS)prior=true;
        else if(a.handled&&a.owner==ART_DRAFT)draft=true;
        else if(a.handled&&(a.owner==ART_REFERENCE||a.owner==ART_REFERENCE_ANSWERS)){reference=true;reference_answers=a.owner==ART_REFERENCE_ANSWERS;}
        else if(a.handled&&a.owner==ART_PASSAGE_ANSWERS)passage_answers=true;
        NamedReferenceRequest current=named_reference_parse(control);
        NamedDraftRequest current_draft={0};if(!named_draft_parse(control,&current_draft)){
            free(canonical);artifact_free(&a);content_request_free(&c);contract_free(&contract);return false;
        }
        if(current.kind==NR_SAVE)reference=true;
        if(current_draft.op==ND_SAVE)draft=true;
        ReferenceRequest ref=reference_parse(control);
        if(ref.kind!=REF_NONE&&ref.kind!=REF_SET&&ref.kind!=REF_CLEAR)reference=true;
        /* Infer control edges from the parsed header; literal words in
           source data must never cause a dependency. */
        const char *request=polite(c.handled&&c.control?c.control:a.handled&&a.control?a.control:control);
        const char *const contextual[]={"what is its ","what was its ","what about it","what about that","compare it ","explain it","describe it","summarize it","rewrite it","format it","make it ","その","それ","前者","後者"};
        const char *const contextual_tail[]={" from the previous answer"," from the last answer"," from the result"," using the previous answer"," based on the result"," using that result"," using it"," about it"};
        if(!selected&&!p->steps[i].source_payload&&(head(request,contextual,sizeof contextual/sizeof *contextual)||any(request,contextual_tail,sizeof contextual_tail/sizeof *contextual_tail)||
            ((strict_action(request)==RA_QUERY||strict_action(request)==RA_READ)&&contextual_control(request))))prior=true;
        TaskMask previous=prior&&i?(UINT32_C(1)<<(i-1)):0;
        if(selected){p->steps[i].requires=mask|previous;p->steps[i].optional_requires=optional&~previous;}
        else p->steps[i].requires|=previous;
        if(contract.owner==1&&i){TaskMask bit=UINT32_C(1)<<(i-1);p->steps[i].requires|=bit;p->steps[i].optional_requires&=~bit;}
        if(contract.owner==2)draft=true;
        if(strict_action(request)==RA_EDIT&&(find(request,"the draft")||find(request,"下書き")))draft=true;
        if(reference)for(size_t j=i;j>0;j--){
            ReferenceKind kind=reference_parse(polite(p->steps[j-1].request)).kind;
            NamedReferenceKind nk=named_reference_parse(p->steps[j-1].request).kind;
            if(kind==REF_SET||kind==REF_CLEAR||nk==NR_SET||nk==NR_UPDATE||nk==NR_SAVE||nk==NR_SELECT||nk==NR_WORKING||nk==NR_RESTORE||nk==NR_DELETE){TaskMask bit=UINT32_C(1)<<(j-1);p->steps[i].requires|=bit;p->steps[i].optional_requires&=~bit;break;}
        }
        /* Source archives are separate from raw sources. A failed read
           may not silently be replaced by the source's older answers. */
        for(size_t j=0;j<i;j++){
            NamedReferenceRequest prev=named_reference_parse(p->steps[j].request);
            bool state=prev.kind==NR_SET||prev.kind==NR_UPDATE||prev.kind==NR_SAVE||prev.kind==NR_DELETE||prev.kind==NR_RESTORE;
            bool read=prev.kind==NR_ASK;
            bool dependency=reference_answers&&reference_parse(p->steps[j].request).kind==REF_ASK;
            if((state||read)&&prev.name[0]){
                if(state&&current.name[0]&&!strcmp(prev.name,current.name))dependency=true;
                if((a.owner==ART_NAMED_REFERENCE||a.owner==ART_NAMED_REFERENCE_ANSWERS)&&a.source_name&&!strcmp(a.source_name,prev.name)&&
                   (state||(read&&a.owner==ART_NAMED_REFERENCE_ANSWERS&&(!a.source_revision||!prev.revision||a.source_revision==prev.revision))))dependency=true;
                for(size_t z=0;z<c.count;z++){
                    const ContentRef *r=&c.sources[z];
                    if((r->owner==CS_NAMED_REFERENCE||r->owner==CS_NAMED_REFERENCE_ANSWERS)&&r->name&&!strcmp(r->name,prev.name)&&
                       (state||(read&&r->owner==CS_NAMED_REFERENCE_ANSWERS&&(!r->revision||!prev.revision||r->revision==prev.revision))))dependency=true;
                }
            }
            if(content_question_mode(p->steps[j].request,NULL,NULL,NULL)!=CONTENT_NONE){
                ContentRequest earlier={0};
                if(!content_request(p->steps[j].request,&earlier)){
                    content_request_free(&earlier);named_draft_request_free(&current_draft);
                    free(canonical);artifact_free(&a);content_request_free(&c);contract_free(&contract);return false;
                }
                for(size_t z=0;z<earlier.count;z++){
                    const ContentRef *r=&earlier.sources[z];
                    if(r->owner!=CS_REFERENCE&&r->owner!=CS_NAMED_REFERENCE)continue;
                    if(reference_answers)dependency=true;
                    if(a.owner==ART_NAMED_REFERENCE_ANSWERS&&a.source_name&&
                       (r->owner==CS_REFERENCE||(r->name&&!strcmp(a.source_name,r->name)&&(!a.source_revision||!r->revision||a.source_revision==r->revision))))dependency=true;
                    for(size_t v=0;v<c.count;v++){
                        const ContentRef *dest=&c.sources[v];
                        if(dest->owner==CS_NAMED_REFERENCE_ANSWERS&&dest->name&&
                           (r->owner==CS_REFERENCE||(r->name&&!strcmp(dest->name,r->name)&&(!dest->revision||!r->revision||dest->revision==r->revision))))dependency=true;
                    }
                }
                content_request_free(&earlier);
            }
            NamedDraftRequest nd={0};
            if(!named_draft_parse(p->steps[j].request,&nd)){
                named_draft_request_free(&current_draft);free(canonical);artifact_free(&a);content_request_free(&c);contract_free(&contract);return false;
            }
            if(nd.name&&(nd.op==ND_SAVE||nd.op==ND_RESTORE||nd.op==ND_DELETE)){
                if(current_draft.name&&chat_equal(current_draft.name,nd.name))dependency=true;
                if(a.owner==ART_NAMED_DRAFT&&a.source_name&&chat_equal(a.source_name,nd.name))dependency=true;
                for(size_t z=0;z<c.count;z++)if(c.sources[z].owner==CS_NAMED&&c.sources[z].name&&chat_equal(c.sources[z].name,nd.name))dependency=true;
            }
            named_draft_request_free(&nd);
            if(dependency){TaskMask bit=UINT32_C(1)<<j;p->steps[i].requires|=bit;p->steps[i].optional_requires&=~bit;}
        }
        named_draft_request_free(&current_draft);
        if(passage_answers)for(size_t j=i;j>0;j--){
            if(passage_header(polite(p->steps[j-1].request))){TaskMask bit=UINT32_C(1)<<(j-1);p->steps[i].requires|=bit;p->steps[i].optional_requires&=~bit;break;}
        }
        if(draft)for(size_t j=i;j>0;j--){
            RequestAction k=strict_action(p->steps[j-1].request);
            if(k==RA_AUTHOR||k==RA_EDIT){
                TaskMask bit=UINT32_C(1)<<(j-1);p->steps[i].requires|=bit;p->steps[i].optional_requires&=~bit;break;
            }
        }
        free(canonical);artifact_free(&a);content_request_free(&c);contract_free(&contract);
    }
    return true;
}
bool task_plan(const char *input,TaskPlan *p){
    *p=(TaskPlan){0};p->english=chat_is_english(input);p->valid=true;
    /* Colon-delimited source content is not a request sequence; likewise
       a narrative's embedded action chain belongs to its plot planner. */
    bool payload=control_payload(input);
    if(strlen(input)>CHAT_TEXT_MAX&&!payload)return true;
    char *parts[TASK_MAX+1]={0};size_t n=lang_notes(input,parts,TASK_MAX+1);
    bool terminal_source=false;
    if(payload){
        bool bounded=false;if(!bounded_parts(parts,n,&bounded)){free_parts(parts,n);return false;}
        if(!n||!bounded||n==1){
            free_parts(parts,n);bool admitted=false;
            if(!source_workflow_parts(input,parts,&n,&terminal_source,&admitted))return false;
            if(!admitted)return true;
        }
    }
    if(!n){const char *after=NULL;bool dep=false;if(inline_transition(input,&after,&dep,false)){p->handled=true;p->valid=false;}return true;}
    size_t begin=0;bool scoped=false;
    for(;begin<n;begin++){bool each=false;if(!workflow_control(parts[begin],&each))break;scoped=true;}
    if(begin==n)goto done;
    const char *initial=first_action(parts[begin]);bool explicit_sequence=false,implicit_sequence=false,dep=false;
    if(!action(initial)||(narrative_request(initial)&&!control_payload(initial)))goto done;
    RequestAction first=strict_action(initial);
    for(size_t i=begin;i<n;i++){
        bool each=false;if(workflow_control(parts[i],&each)){scoped=true;continue;}
        if(i>begin&&(transition(parts[i],&dep)||guard_start(parts[i])))explicit_sequence=true;
        const char *after=NULL;const char *s=i==begin?initial:parts[i];
        if(!(terminal_source&&i==n-1)){
            if(inline_transition(s,&after,&dep,false))explicit_sequence=true;
            else if(inline_transition(s,&after,&dep,true))implicit_sequence=true;
        }
        if(i>begin&&first!=RA_NONE){
            RequestAction k=strict_action(s);
            if(k!=RA_NONE&&(k!=RA_QUERY||first!=RA_QUERY))implicit_sequence=true;
        }
    }
    if(!explicit_sequence&&!implicit_sequence&&!scoped)goto done;
    p->handled=true;
    if(n>TASK_MAX){p->valid=false;goto done;}
    for(size_t i=0;i<n&&p->valid;i++){
        bool each=false;const char *scope=workflow_control(parts[i],&each);
        if(scope){if(!workflow_add_control(p,scope,each)){task_free(p);for(size_t j=0;j<n;j++)free(parts[j]);return false;}continue;}
        bool dependent=false;TaskGuard guard={0};const char *a=i==begin?initial:transition(parts[i],&dependent);
        if(i!=begin&&!a&&guard_start(parts[i])){
            a=guarded_transition(parts[i],p,&guard);
            if(!a){p->valid=false;break;}
        }
        if(!a){
            bool attached=false;
            if(!step_constraint(p,parts[i],&attached)){task_free(p);for(size_t j=0;j<n;j++)free(parts[j]);return false;}
            if(attached)continue;
            if(strict_action(parts[i])!=RA_NONE)a=parts[i];
            else {p->valid=false;continue;}
        }
        for(;;){
            const char *after=NULL;bool next_dep=false;
            bool terminal=terminal_source&&i==n-1;
            const char *z=terminal?NULL:inline_transition(a,&after,&next_dep,true);
            if(!step_add(p,a,z?z:a+strlen(a),dependent,guard,terminal)){task_free(p);for(size_t j=0;j<n;j++)free(parts[j]);return false;}
            if(!z||!p->valid)break;
            a=after;dependent=next_dep;
        }
    }
    if(p->n<2&&!scoped)p->valid=false;
    if(!p->n)p->valid=false;
    /* A speculative implicit split cannot consume a declarative source
       clause or an unrecognized nested operand. Keep original parser
       ownership unless the user explicitly declared a workflow/scope. */
    if(!p->valid&&!explicit_sequence&&!scoped){task_free(p);goto done;}
    if(p->valid&&!bind_edges(p)){task_free(p);for(size_t j=0;j<n;j++)free(parts[j]);return false;}
    p->query_group=p->valid&&p->n>1;
    for(size_t i=0;i<p->n&&p->query_group;i++)if(strict_action(p->steps[i].request)!=RA_QUERY||p->steps[i].requires||p->steps[i].guard.active||p->steps[i].source_payload)p->query_group=false;
done:
    for(size_t i=0;i<n;i++)free(parts[i]);
    return true;
}
void artifact_free(ArtifactPlan *p){free(p->genre);free(p->topic);free(p->control);free(p->source_name);*p=(ArtifactPlan){0};}
static const char *delimiter(const char *s,size_t *w){
    for(const char *p=s;*p;p++){
        if(*p==':'||*p=='\n'){*w=1;return p;}
        if(at(p,"：")){*w=3;return p;}
    }
    *w=0;return s+strlen(s);
}
static char *span(const char *a,const char *b){
    char *v=chat_slice(a,(size_t)(b-a)),*t=v?chat_trim(v):NULL;free(v);return t;
}
static const char *outside_find(const char *s,const char *pattern){
    const char *stack[16];size_t depth=0;
    for(const char *p=s;*p;){
        if(depth&&*p=='\\'&&p[1]&&at(stack[depth-1],"\"")){p+=2;continue;}
        if(depth&&at(p,stack[depth-1])){p+=strlen(stack[--depth]);continue;}
        const char *close=NULL;size_t n=opening(p,&close);
        if(n){if(depth==16)return NULL;stack[depth++]=close;p+=n;continue;}
        if(!depth&&at(p,pattern))return p;
        p++;
    }
    return NULL;
}
static bool parse_genre(ArtifactPlan *p,const char *s,const char *stop){
    const char *const verbs[]={"write ","draft ","prepare ","create ","compose ","generate ","produce ","make "};
    const char *a=s;
    for(size_t i=0;i<sizeof(verbs)/sizeof(*verbs);i++)if(at(a,verbs[i])){a+=strlen(verbs[i]);break;}
    if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;else if(at(a,"the "))a+=4;
    if(a>=stop)return true;
    p->genre=span(a,stop);if(!p->genre)return false;finish(p->genre);return true;
}
/* Source selectors are recognized only at an operation's source
 * complement; they are not substituted into a new natural-language
 * prompt. Output controls after the complement retain their own parser. */
static bool artifact_step_selection(const char *s,bool en,TaskSelection *selection){
    *selection=(TaskSelection){0};
    const char *a=NULL,*z=NULL;
    if(en){
        const char *const heads[]={"summarize ","paraphrase ","rephrase ","turn ","format "};
        for(size_t i=0;i<sizeof heads/sizeof *heads;i++)if(at(s,heads[i])){a=s+strlen(heads[i]);break;}
        if(!a){
            const char *const cuts[]={" from "," based on "," using "," of "};
            for(size_t i=0;i<sizeof cuts/sizeof *cuts;i++){
                const char *x=find(s,cuts[i]);if(x&&(!a||x<a))a=x+strlen(cuts[i]);
            }
        }
        if(!a)return true;
        z=a+strlen(a);
        const char *const tails[]={" into "," in exactly "," in at least "," in at most "," in bullet points"," as a table"," in a table"," briefly"," in plain "," in simple "};
        for(size_t i=0;i<sizeof tails/sizeof *tails;i++){const char *x=find(a,tails[i]);if(x&&x<z)z=x;}
    }else{
        a=s;const char *const cuts[]={"から","を使って","に基づいて","を","について"};
        for(size_t i=0;i<sizeof cuts/sizeof *cuts;i++){const char *x=find(a,cuts[i]);if(x&&(!z||x<z))z=x;}
        if(!z)return true;
    }
    char *scope=span(a,z);if(!scope)return false;
    bool ok=task_selection(scope,selection);free(scope);return ok;
}

/* Named source selection is a typed operand, not a substring match.
 * The same selector is used by content synthesis; the name/edition are
 * never converted to a textual command or implicitly selected. */
static bool artifact_named_selection(const char *s,ArtifactPlan *p,bool *recognized,bool *valid){
    *recognized=false;*valid=false;
    const char *a=NULL,*z=NULL;
    if(p->english){
        const char *const heads[]={"summarize ","paraphrase ","rephrase ","rewrite ","turn ","format "};
        for(size_t i=0;i<sizeof heads/sizeof *heads;i++)if(at(s,heads[i])){a=s+strlen(heads[i]);break;}
        if(!a){
            const char *const cuts[]={" from "," based on "," using "," of "};
            const char *best=NULL;size_t w=0;
            for(size_t i=0;i<sizeof cuts/sizeof *cuts;i++){const char *x=outside_find(s,cuts[i]);if(x&&(!best||x<best)){best=x;w=strlen(cuts[i]);}}
            if(best)a=best+w;
        }
        if(!a)return true;
        z=a+strlen(a);
        const char *const tails[]={" into "," in exactly "," in at least "," in at most "," in bullet points"," as a table"," in a table"," briefly"," in plain "," in simple "," in your own words"," into bullet points"};
        for(size_t i=0;i<sizeof tails/sizeof *tails;i++){const char *x=outside_find(a,tails[i]);if(x&&x<z)z=x;}
    }else{
        a=s;const char *const cuts[]={"から","を使って","に基づいて","を","について"};
        for(size_t i=0;i<sizeof cuts/sizeof *cuts;i++){const char *x=outside_find(a,cuts[i]);if(x&&(!z||x<z))z=x;}
        if(!z)return true;
    }
    char *scope=span(a,z);if(!scope)return false;finish(scope);
    ContentRef ref={0};bool ok=content_named_source(scope,&ref,recognized,valid);free(scope);
    if(ok&&*recognized){
        p->owner=ref.owner==CS_NAMED_REFERENCE?ART_NAMED_REFERENCE:ref.owner==CS_NAMED_REFERENCE_ANSWERS?ART_NAMED_REFERENCE_ANSWERS:ART_NAMED_DRAFT;
        p->source_name=ref.name;ref.name=NULL;p->source_revision=ref.revision;
    }
    free(ref.name);return ok;
}
unsigned task_answer_sources(const char *scope,bool exact){
    const char *const passage[]={"the passage answers","all passage answers","accepted passage answers","the accepted passage answers","answers about the passage","all answers about the passage","the answers about the passage","提示資料への採用回答","提示資料への全回答"};
    const char *const ref[]={"the reference answers","all reference answers","accepted reference answers","the accepted reference answers","answers about the reference","all answers about the reference","the answers about the reference","参照資料への全回答","参照資料への採用回答"};
    unsigned mask=0;
    for(size_t i=0;i<sizeof passage/sizeof *passage;i++)if(exact?chat_equal(scope,passage[i]):find(scope,passage[i])!=NULL)mask|=1;
    for(size_t i=0;i<sizeof ref/sizeof *ref;i++)if(exact?chat_equal(scope,ref[i]):find(scope,ref[i])!=NULL)mask|=2;
    return mask;
}
bool artifact_plan(const char *input,ArtifactPlan *p){
    *p=(ArtifactPlan){0};size_t width=0;const char *end=delimiter(input,&width);
    if((size_t)(end-input)>CHAT_TEXT_MAX)return true;
    char *h=span(input,end);if(!h)return false;
    const char *s=polite(h);p->english=chat_is_english(s);
    const char *const rephrase[]={"paraphrase ","rephrase ","rewrite in other words","in your own words","言い換え","別の表現","別の言い回し"};
    const char *const writes[]={"write ","draft ","prepare ","create ","compose ","generate ","produce ","turn ","make "};
    const char *const ja_writes[]={"を書いて","を作成して","を作って","にして","にまとめて","を起草して","を執筆して"};
    const char *const ref[]={"the reference","retained reference","参照資料"};
    const char *const draft[]={"the draft","current draft","active document","下書き","前の文書"};
    const char *const previous[]={"the previous answer","the last answer","the result","the answer above","previous response","that answer","that result","直前の回答","前の回答","直前の結果","その回答","その結果","計算結果","調査結果","検索結果"};
    const char *const inline_mark[]={"from these notes","from the following notes","from this material","from the following material","based on these notes","based on the following notes","using these notes","using the following notes","from the supplied material","素材から","メモから","資料から","次のメモ","次の素材","以下の資料","以下のメモ"};
    const char *const summaries[]={"summarize ","summary of ","要約"};
    const char *const bullets[]={"bullet points","bullet list","箇条書き"};
    const char *const tables[]={"as a table","into a table","表形式","表に"};
    bool rw=(head(s,rephrase,3)||find(s,"言い換えて")||find(s,"別の表現にして")||find(s,"別の言い回しにして")||(at(s,"rewrite ")&&find(s,"in your own words"))),wr=head(s,writes,sizeof(writes)/sizeof(*writes))||any(s,ja_writes,sizeof(ja_writes)/sizeof(*ja_writes));
    bool sum=any(s,summaries,sizeof(summaries)/sizeof(*summaries)),bullet=any(s,bullets,sizeof(bullets)/sizeof(*bullets)),table=any(s,tables,sizeof(tables)/sizeof(*tables));
    bool in=any(s,inline_mark,sizeof(inline_mark)/sizeof(*inline_mark));
    bool r=any(s,ref,sizeof(ref)/sizeof(*ref)),d=any(s,draft,sizeof(draft)/sizeof(*draft)),a=any(s,previous,sizeof(previous)/sizeof(*previous));
    unsigned answer_sources=task_answer_sources(s,false);
    if(answer_sources&2)r=find(s,"the reference and ")||find(s," and the reference ")||find(s,"参照資料と")||find(s,"と参照資料");
    size_t owners=(size_t)r+(size_t)d+(size_t)a+(size_t)((answer_sources&1)!=0)+(size_t)((answer_sources&2)!=0);
    if(!rw&&!wr&&!sum&&!bullet&&!table){free(h);return true;}
    if(!artifact_step_selection(s,p->english,&p->selection)){free(h);return false;}
    bool task=p->selection.handled,named=false,named_valid=false;
    if(!artifact_named_selection(s,p,&named,&named_valid)){free(h);artifact_free(p);return false;}
    /* "the result of step N" is an explicit step operand, not the
       previous answer. Other simultaneous owners require content mode. */
    if(task){a=false;owners=(size_t)r+(size_t)d+(size_t)((answer_sources&1)!=0)+(size_t)((answer_sources&2)!=0);}
    /* Existing explicit section / structured requests and old literal edit
       contracts retain their earlier route. Only a source-bound operation
       or an explicit semantic rewrite is compiled here. */
    const char *about=p->english?find(s," about "):find(s,"について");
    const char *const fiction[]={"story","scene","poem","haiku","fiction","dialogue","物語","小説","詩","俳句","会話劇"};
    bool topic=wr&&!rw&&!in&&!owners&&!task&&!named&&!width&&about&&!any(s,fiction,sizeof(fiction)/sizeof(*fiction));
    if(!rw&&!in&&!owners&&!topic&&!task&&!named){free(h);return true;}
    p->handled=true;p->valid=named?(named_valid&&!width&&!task):owners<=1&&!(width&&owners)&&(!task||(!owners&&!width&&p->selection.valid));
    if(!named)p->owner=task?ART_TASK:topic?ART_TOPIC:(answer_sources&1)?ART_PASSAGE_ANSWERS:(answer_sources&2)?ART_REFERENCE_ANSWERS:r?ART_REFERENCE:d?ART_DRAFT:a?ART_PREVIOUS:width?ART_INLINE:ART_NO_SOURCE;
    p->literal=width?end+width:NULL;p->layout=table?R_TABLE:bullet?R_BULLETS:R_PARAGRAPHS;
    p->op=rw?ART_REPHRASE:topic?ART_WRITE:sum?ART_SUMMARY:table||bullet?ART_FORMAT:ART_WRITE;
    p->control=h;
    if(topic){
        const char *start=p->english?about+7:s,*stop=p->english?s+strlen(s):about;
        if(p->english){
            const char *const tails[]={" in bullet"," as a table"," in exactly"," for beginners"," for children"," in plain"," briefly"," in detail"};
            for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++){const char *z=find(start,tails[i]);if(z&&z<stop)stop=z;}
        }
        p->topic=span(start,stop);if(!p->topic){artifact_free(p);return false;}finish(p->topic);
        if(!*p->topic)p->valid=false;
    }
    if(p->op==ART_WRITE){
        /* Keep an open genre label, not an enumerated topic. */
        const char *stop=topic&&p->english?about:s+strlen(s);
        const char *const cuts[]={" from "," using "," based on "," with "," into "," of "};
        if(p->english&&at(s,"turn ")){const char *z=named?outside_find(s," into "):find(s," into ");if(z){s=z+6;}}
        else for(size_t i=0;i<sizeof(cuts)/sizeof(*cuts);i++){const char *z=named?outside_find(s,cuts[i]):find(s,cuts[i]);if(z&&z<stop)stop=z;}
        if(p->english){if(!parse_genre(p,s,stop)){artifact_free(p);return false;}}
        else {
            const char *label=chat_contains(s,"メール")?"メール":chat_contains(s,"報告")?"報告書":chat_contains(s,"提案")?"提案書":chat_contains(s,"論説")?"論説文":"文書";
            p->genre=chat_dup(label);if(!p->genre){artifact_free(p);return false;}
        }
        if(!p->genre||!*p->genre||strlen(p->genre)>256)p->valid=false;
    }
    return true;
}
/* Recognized relation transformations are re-parsed and checked for
 * identical orientation, polarity and operands. Nonmatching spans remain
 * source material rather than being silently rewritten. */
static bool frame_match(const ConvFrame *a,const ConvFrame *b){
    return a->relation==b->relation&&a->negative==b->negative&&
        a->left&&b->left&&chat_equal(a->left,b->left)&&
        ((a->right&&b->right&&chat_equal(a->right,b->right))||(!a->right&&!b->right))&&
        ((a->subject&&b->subject&&chat_equal(a->subject,b->subject))||(!a->subject&&!b->subject));
}
static char *surface_case(const char *s,bool initial){
    char *v=chat_dup(s);if(!v)return NULL;
    const char *const words[]={"the ","a ","an ","we ","you ","they ","he ","she ","it "};
    if(head(v,words,sizeof(words)/sizeof(*words)))v[0]=(char)(initial?toupper((unsigned char)v[0]):tolower((unsigned char)v[0]));
    return v;
}
static bool property_alternative(const char *s,char **out){
    Knowledge empty={0},a={0},b={0};ChatBuf form={0},alt={0};bool ok=true;
    if(!passage_fact(&empty,&a,s)||a.count!=1){kb_close(&a);return true;}
    Fact *f=&a.facts[0];char *literal=chat_dup(s);if(!literal){kb_close(&a);return false;}finish(literal);
    bool en=chat_is_english(s);
    if(en){
        /* Exactly reconstruct the input grammar before changing it. This
           excludes compound or otherwise partially parsed statements. */
        const char *const articles[]={"","The "};
        const char *const apostrophes[]={"'s","’s"};
        for(size_t i=0;i<2&&!alt.n;i++)for(size_t j=0;j<2&&!alt.n;j++){
            free(form.s);form=(ChatBuf){0};cb_fmt(&form,"%s%s%s %s is %s",articles[i],f->subject,apostrophes[j],f->relation,f->value);
            if(chat_equal(form.s,literal))cb_fmt(&alt,"The %s of %s%s is %s.",f->relation,i?"the ":"",f->subject,f->value);
        }
        for(size_t i=0;i<2&&!alt.n;i++){
            free(form.s);form=(ChatBuf){0};cb_fmt(&form,"The %s of %s%s is %s",f->relation,i?"the ":"",f->subject,f->value);
            if(chat_equal(form.s,literal))cb_fmt(&alt,"%s%s's %s is %s.",articles[i],f->subject,f->relation,f->value);
        }
    }else {
        cb_fmt(&form,"%sの%sは%sです",f->subject,f->relation,f->value);
        size_t vn=strlen(f->value);
        bool adjective_like=(vn>=3&&!strcmp(f->value+vn-3,"い"))||(vn>=9&&!strcmp(f->value+vn-9,"かった"));
        if(chat_equal(form.s,literal)&&!adjective_like)cb_fmt(&alt,"%sの%sは%sである。",f->subject,f->relation,f->value);
        else{
            free(form.s);form=(ChatBuf){0};cb_fmt(&form,"%sの%sは%sである",f->subject,f->relation,f->value);
            if(chat_equal(form.s,literal))cb_fmt(&alt,"%sの%sは%sです。",f->subject,f->relation,f->value);
        }
    }
    ok=!form.failed&&!alt.failed;
    if(ok&&alt.n&&passage_fact(&empty,&b,alt.s)&&b.count==1&&chat_equal(f->subject,b.facts[0].subject)&&chat_equal(f->relation,b.facts[0].relation)&&chat_equal(f->value,b.facts[0].value)){
        *out=cb_take(&alt);ok=*out!=NULL;
    }
    free(literal);free(form.s);free(alt.s);kb_close(&a);kb_close(&b);return ok;
}
static bool clause_alternative(const Knowledge *k,const char *s,char **out){
    if(!chat_is_english(s)){bool ok=morph_register_ja(k,s,out);if(!ok||*out)return ok;return property_alternative(s,out);}
    DocRewriteVariants alternatives={0};bool ok=doc_rewrite_variants(k,s,&alternatives);
    if(ok&&alternatives.n){*out=alternatives.text[0];alternatives.text[0]=NULL;}
    doc_rewrite_variants_free(&alternatives);
    if(ok&&!*out)ok=property_alternative(s,out);
    return ok;
}
static bool rephrase_unit(const Knowledge *k,const char *s,bool productive,char **out){
    *out=NULL;size_t n=strlen(s);
    if(!n||n>CHAT_TEXT_MAX||s[n-1]=='?'||s[n-1]=='!'||strstr(s,"！")||strpbrk(s,"\"\r\n")||strstr(s,"？")||strstr(s,"「")||strstr(s,"『")||strstr(s,"“")||s[0]=='#')return true;
    Knowledge vocab=*k;vocab.facts=NULL;vocab.count=vocab.capacity=0;vocab.memory_path=NULL;
    ConvPlan a={0},b={0};
    if(!conv_parse(&vocab,s,NULL,&a))return false;
    if(!a.handled||a.ambiguous||a.contextual||a.act!=CV_RESPOND||a.count!=1||!a.frames[0].right){conv_free(&a);return productive?clause_alternative(k,s,out):property_alternative(s,out);}
    const ConvFrame *f=&a.frames[0];ChatBuf text={0};
    /* Alternate surface forms bind the same full operand spans. Do not
       alter embedded negation, tense, numbers, qualification or quotation. */
    if(f->english){
        char *l=surface_case(f->left,false),*r=surface_case(f->right,false),*li=surface_case(f->left,true),*ri=surface_case(f->right,true);
        if(!l||!r||!li||!ri){free(l);free(r);free(li);free(ri);conv_free(&a);return false;}
        if(f->relation==CV_REASON&&find(s," because "))cb_fmt(&text,"Because %s, %s.",l,r);
        else if(f->relation==CV_REASON&&at(s,"because "))cb_fmt(&text,"%s because %s.",ri,l);
        else if(f->relation==CV_CONDITION&&at(s,"if "))cb_fmt(&text,"Provided that %s, %s.",l,r);
        else if(f->relation==CV_CONDITION&&(find(s," provided that ")||at(s,"provided that ")))cb_fmt(&text,"If %s, %s.",l,r);
        else if(f->relation==CV_CONTRAST&&find(s," but "))cb_fmt(&text,"Although %s, %s.",l,r);
        else if(f->relation==CV_CONTRAST&&at(s,"although "))cb_fmt(&text,"%s but %s.",li,r);
        else if(f->relation==CV_PURPOSE&&find(s," so that "))cb_fmt(&text,"%s in order that %s.",f->right,f->left);
        else if(f->relation==CV_PURPOSE&&find(s," in order that "))cb_fmt(&text,"%s so that %s.",f->right,f->left);
        free(l);free(r);free(li);free(ri);
    }else{
        if(f->relation==CV_REASON&&(strstr(s,"ので")||strstr(s,"から、"))&&!strstr(s,"という理由で"))cb_fmt(&text,"%sという理由で、%s。",f->left,f->right);
        else if(f->relation==CV_REASON&&strstr(s,"という理由で、"))cb_fmt(&text,"%sので、%s。",f->left,f->right);
        else if(f->relation==CV_CONDITION&&(strstr(s,"なら")||strstr(s,"場合、"))&&!strstr(s,"という条件で"))cb_fmt(&text,"%sという条件で、%s。",f->left,f->right);
        else if(f->relation==CV_CONDITION&&strstr(s,"という条件で、"))cb_fmt(&text,"%sなら、%s。",f->left,f->right);
    }
    bool ok=!text.failed;
    /* The parser normalizes terminal punctuation only. A question or
       exclamation is not a declarative sentence to paraphrase here. */
    if(ok&&text.n&&!chat_equal(s,text.s)&&s[n-1]!='!'&&!strstr(s,"！")){
        ok=conv_parse(&vocab,text.s,NULL,&b);
        if(ok&&b.handled&&!b.ambiguous&&!b.contextual&&b.act==CV_RESPOND&&b.count==1&&frame_match(f,&b.frames[0])){*out=cb_take(&text);ok=*out!=NULL;}
    }
    free(text.s);conv_free(&a);conv_free(&b);if(ok&&productive&&!*out)ok=clause_alternative(k,s,out);return ok;
}
/* The authoring plan can use multiple verified syntactic surfaces for
 * the same source. Selection is over semantic-preserving candidates,
 * not text padding, deletion, or benchmark-specific output. */
#define REWRITE_SEARCH_UNITS 32
#define REWRITE_SEARCH_BUDGET 96
typedef struct {DocRewriteVariants alternatives;char *join;} RewriteUnit;
static bool add_rewrite(RewriteUnit *u,char *v){
    if(!v)return true;
    for(size_t i=0;i<u->alternatives.n;i++)if(chat_equal(u->alternatives.text[i],v)){free(v);return true;}
    if(u->alternatives.n==DOC_REWRITE_VARIANTS){free(v);return true;}
    u->alternatives.text[u->alternatives.n++]=v;return true;
}
static bool rewrite_pack(char *const *parts,const RewriteUnit *units,size_t n,const size_t *choices,const bool *join,char **text,size_t *changed){
    *changed=0;*text=NULL;ChatBuf b={0};bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        if(i)ok=cb_add(&b,"\n");
        if(!ok)break;
        if(join&&join[i]&&units[i].join&&i+1<n){ok=cb_add(&b,units[i].join);*changed+=2;i++;continue;}
        size_t k=choices?choices[i]:0;const DocRewriteVariants *v=&units[i].alternatives;
        if(v->n){if(k>=v->n){free(b.s);return false;}ok=cb_add(&b,v->text[k]);(*changed)++;}
        else ok=cb_add(&b,parts[i]);
    }
    if(!ok){free(b.s);return false;}
    if(b.n>CHAT_DOCUMENT_MAX){free(b.s);return true;}
    if(b.n){*text=cb_take(&b);return *text!=NULL;}
    free(b.s);return true;
}
static bool rewrite_fit(const OutContract *contract,const char *s,bool *fulfilled){
    *fulfilled=true;if(!contract||!contract->handled)return true;
    char *candidate=NULL,*observation=NULL;bool ok=contract_realize(contract,s,&candidate,fulfilled,&observation);
    free(candidate);free(observation);return ok;
}
static bool consider_rewrite(const OutContract *contract,char *const *parts,const RewriteUnit *units,size_t n,const size_t *choices,const bool *join,char **best,size_t *coverage,bool *found){
    char *candidate=NULL;size_t changed=0;
    if(!rewrite_pack(parts,units,n,choices,join,&candidate,&changed))return false;
    if(!candidate)return true;
    bool fit=false,ok=true;
    if(changed==n)ok=rewrite_fit(contract,candidate,&fit);
    if(ok&&fit){free(*best);*best=candidate;*coverage=changed;*found=true;return true;}
    if(ok&&changed>*coverage){free(*best);*best=candidate;*coverage=changed;candidate=NULL;}
    free(candidate);return ok;
}
static bool reform_document(const Knowledge *k,const char *source,const OutContract *contract,char **candidate,size_t *changed,size_t *units){
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(source,parts,CHAT_DOCUMENT_SEGMENTS);*units=n;
    RewriteUnit *plans=calloc(n?n:1,sizeof(*plans));if(!plans){for(size_t i=0;i<n;i++)free(parts[i]);free(parts);return false;}
    bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        char *alt=NULL;ok=rephrase_unit(k,parts[i],!chat_is_english(parts[i]),&alt);
        if(ok)ok=add_rewrite(&plans[i],alt);else free(alt);
        DocRewriteVariants variants={0};
        if(ok&&(n<=REWRITE_SEARCH_UNITS||!plans[i].alternatives.n))ok=doc_rewrite_variants(k,parts[i],&variants);
        for(size_t j=0;j<variants.n&&ok;j++){char *s=variants.text[j];variants.text[j]=NULL;ok=add_rewrite(&plans[i],s);}
        doc_rewrite_variants_free(&variants);
    }
    bool found=false;size_t budget=REWRITE_SEARCH_BUDGET;
    if(ok&&n)ok=consider_rewrite(contract,parts,plans,n,NULL,NULL,candidate,changed,&found);
    /* A whole-source conjunction is a single verified semantic
       transformation, rather than repeated pairwise concatenation. */
    if(ok&&!found&&n>2&&n<=REWRITE_SEARCH_UNITS){
        char *joined=NULL;ok=doc_rewrite_join_many(k,(const char *const *)parts,n,&joined);
        if(ok&&joined){
            bool fit=false;ok=rewrite_fit(contract,joined,&fit);
            if(ok&&fit){free(*candidate);*candidate=joined;joined=NULL;*changed=n;found=true;}
        }
        free(joined);
    }
    if(ok&&!found&&n<=REWRITE_SEARCH_UNITS&&n){
        for(size_t i=0;i+1<n&&ok;i++)ok=doc_rewrite_join(k,parts[i],parts[i+1],&plans[i].join);
        size_t choice[REWRITE_SEARCH_UNITS]={0};bool joined[REWRITE_SEARCH_UNITS]={false};
        /* First vary independently verified local surfaces. */
        while(ok&&!found&&budget){
            budget--;
            size_t j=n;
            while(j){j--;size_t v=plans[j].alternatives.n;
                if(v>1&&choice[j]+1<v){choice[j]++;break;}
                choice[j]=0;
            }
            if(!j&&!choice[0])break;
            ok=consider_rewrite(contract,parts,plans,n,choice,NULL,candidate,changed,&found);
        }
        /* Then try legal nonoverlapping proposition joins. Keep all
           original source units counted in the coverage requirement. */
        if(!found&&ok){
            memset(choice,0,sizeof choice);
            for(size_t start=0;start<n&&ok&&!found;start++){
                memset(joined,0,sizeof joined);
                for(size_t i=start;i+1<n&&ok&&!found;i++)if(plans[i].join){
                    joined[i]=true;ok=consider_rewrite(contract,parts,plans,n,choice,joined,candidate,changed,&found);i++;
                }
                if(start>=7)break;
            }
        }
    }
    for(size_t i=0;i<n;i++){doc_rewrite_variants_free(&plans[i].alternatives);free(plans[i].join);free(parts[i]);}
    free(plans);free(parts);
    if(!ok){free(*candidate);*candidate=NULL;}return ok;
}
bool artifact_realize(const Knowledge *k,const ArtifactPlan *p,const char *source,char **candidate,size_t *changed,size_t *units,const ContentMaterial *source_material,ContentMaterial **material,const OutContract *contract,bool *semantic_complete){
    *semantic_complete=true;*material=NULL;*candidate=NULL;*changed=0;*units=0;if(!source||!*source)return true;
    if(p->op==ART_REPHRASE){
        bool ok=reform_document(k,source,contract,candidate,changed,units);
        bool additions=contract&&(contract->prefix||contract->suffix);
        if(contract)for(size_t j=0;j<contract->rule_count;j++)if(contract->rules[j].measure==OM_PREFIX||contract->rules[j].measure==OM_SUFFIX)additions=true;
        if(ok&&*changed&&*changed==*units&&!additions&&source_material)ok=content_material_clone(source_material,material);
        if(!ok){free(*candidate);*candidate=NULL;}
        return ok;
    }
    /* Generic authorship can use the same semantic content engine when
       a source fully supports integrated facts/relationships, rather
       than mechanically restating independent sentences. Correspondence
       and explicit rhetoric retain their specialized roles. */
    if(p->op==ART_WRITE&&(p->owner==ART_INLINE||p->owner==ART_REFERENCE||p->owner==ART_DRAFT||p->owner==ART_NAMED_REFERENCE||p->owner==ART_NAMED_DRAFT)&&p->genre&&
       !find(p->genre,"email")&&!find(p->genre,"letter")&&!find(p->genre,"e-mail")&&!find(p->genre,"メール")&&!discourse_anchor(source)){
        ContentRequest request={0};request.mode=CONTENT_SYNTHESIZE;request.english=p->english;request.genre=p->genre;request.layout=p->layout;request.document=true;request.format=contract;
        ContentSource body={p->source_label?p->source_label:(p->english?"Supplied material":"提示資料"),source,source_material,NULL};ContentOutput generated={0};
        if(!content_compose(k,&request,&body,1,&generated))return false;
        if(generated.conflict||generated.limited){
            *semantic_complete=false;*candidate=generated.text;generated.text=NULL;
            *units=generated.units;*changed=generated.derived;content_output_free(&generated);return true;
        }
        if(generated.complete&&(generated.base||(generated.derived&&generated.units>1))){
            if(generated.base){*candidate=generated.base;generated.base=NULL;}
            else {*candidate=generated.text;generated.text=NULL;}*material=generated.material;generated.material=NULL;*units=generated.units;*changed=generated.derived;content_output_free(&generated);return true;
        }
        content_output_free(&generated);
    }
    if(p->op==ART_SUMMARY||p->op==ART_FORMAT||(p->op==ART_WRITE&&p->layout==R_TABLE)){
        RequestPlan r={0};r.kind=p->op==ART_SUMMARY?R_SOURCE_SUMMARY:R_SOURCE_REWRITE;r.layout=p->layout;r.english=p->english;r.source=(char*)source;
        return request_document(&r,candidate);
    }
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(source,parts,CHAT_DOCUMENT_SEGMENTS);*units=n;
    ChatBuf out={0};bool ok=true;
    bool correspondence=p->op==ART_WRITE&&p->genre&&(find(p->genre,"email")||find(p->genre,"e-mail")||find(p->genre,"letter")||find(p->genre,"メール"));
    if(p->op==ART_WRITE&&p->genre&&*p->genre&&!correspondence)ok=cb_fmt(&out,"## %s\n\n",p->genre);
    for(size_t i=0;i<n;i++){
        char *alt=NULL;
        if(ok)ok=rephrase_unit(k,parts[i],p->op==ART_REPHRASE,&alt);
        if(ok){if(alt)(*changed)++;if(i)ok=cb_add(&out,"\n");if(ok&&p->op==ART_WRITE&&p->layout==R_BULLETS)ok=cb_add(&out,"- ");if(ok)ok=cb_add(&out,alt?alt:parts[i]);}
        free(alt);free(parts[i]);
    }
    free(parts);
    if(ok&&n&&out.n<=CHAT_DOCUMENT_MAX&&(p->op!=ART_REPHRASE||*changed)){
        if(correspondence)ok=compose_correspondence(out.s,p->english,candidate);
        else {*candidate=cb_take(&out);ok=*candidate!=NULL;}
    }
    free(out.s);return ok;
}

void result_free(ResultSet *r){
    for(size_t i=0;i<r->n;i++){ResultItem *a=&r->items[i];free(a->subject);free(a->relation);free(a->value);free(a->origin);free(a->document);}
    *r=(ResultSet){0};
}
bool result_add(ResultSet *r,ResultKind kind,const char *subject,const char *relation,const char *value,const char *origin,bool supplied){
    if(r->n==RESULT_MAX){r->complete=false;return true;}
    ResultItem *a=&r->items[r->n++];
    *a=(ResultItem){kind,chat_dup(subject),chat_dup(relation),chat_dup(value),chat_dup(origin),supplied,NULL};
    return a->subject&&a->relation&&a->value&&a->origin;
}
bool result_add_source_answer(ResultSet *r,const char *question,const char *answer,const char *origin,const char *document){
    size_t i=r->n;
    if(!document||!*document||!result_add(r,RESULT_SOURCE_ANSWER,question,"answer",answer,origin,true))return false;
    if(r->n==i)return true;
    r->items[i].document=chat_dup(document);return r->items[i].document!=NULL;
}
bool result_material(const ResultSet *r,bool en,char **source){
    *source=NULL;if(!r->complete||!r->n)return true;
    ChatBuf b={0};bool ok=true;
    for(size_t i=0;i<r->n&&ok;i++){
        const ResultItem *a=&r->items[i];size_t n=strlen(a->value);
        if(i)ok=cb_add(&b,"\n\n");
        if(!ok)break;
        if(a->kind==RESULT_SOURCE_ANSWER){
            ok=a->document&&cb_fmt(&b,en?"Retrieved answer to %s\nAnswer: %s\nSource statement: %s":"取得資料に基づく質問：%s\n回答：%s\n資料の記述：%s",a->subject,a->value,a->document);
            if(ok&&*a->origin)ok=cb_fmt(&b,en?"\nEvidence: %s":"\n根拠：%s",a->origin);
            continue;
        }
        if(a->kind==RESULT_CALC)ok=cb_fmt(&b,en?"The calculation yields %s":"計算結果は%sです",a->value);
        else if(a->kind==RESULT_ANALYSIS)ok=cb_fmt(&b,en?"Analysis within the supplied premises: %s":"提示前提の範囲での分析：%s",a->value);
        else if(a->kind==RESULT_SOURCE)ok=cb_fmt(&b,en?"The retrieved material states: %s":"取得資料には次の記述があります：%s",a->value);
        else if(a->supplied)ok=en?cb_fmt(&b,"According to the supplied material, the recorded %s of %s is %s",a->relation,a->subject,a->value):cb_fmt(&b,"提示資料によると、%sの%sは%sです",a->subject,a->relation,a->value);
        else if(en)ok=cb_fmt(&b,"The recorded %s of %s is %s",a->relation,a->subject,a->value);
        else ok=cb_fmt(&b,"記録上、%sの%sは%sです",a->subject,a->relation,a->value);
        if(ok&&(!n||(a->value[n-1]!='.'&&a->value[n-1]!='!'&&a->value[n-1]!='?'&&!(n>=3&&(!strcmp(a->value+n-3,"。")||!strcmp(a->value+n-3,"！")||!strcmp(a->value+n-3,"？"))))))ok=cb_add(&b,en?".":"。");
        if(ok&&*a->origin)ok=cb_fmt(&b,en?"\nEvidence: %s":"\n根拠：%s",a->origin);
    }
    if(ok&&b.n<=CHAT_DOCUMENT_MAX){*source=cb_take(&b);ok=*source!=NULL;}
    free(b.s);return ok;
}

/* Retain the adopted result coordinates separately from visible prose.
 * Storage exhaustion makes a source unavailable, not a fabricated fact. */
/* Join only complete adopted result sets. Partial records stay with
 * their individual owner; neither a successful sibling nor a textual
 * answer proves a missing coordinate. */
bool result_append_closed(ResultSet *dest,const ResultSet *src){
    if(!dest->complete)return true;
    if(!src||!src->complete||!src->n||src->n>RESULT_MAX-dest->n){dest->complete=false;return true;}
    for(size_t i=0;i<src->n;i++){
        const ResultItem *a=&src->items[i];
        if(!(a->kind==RESULT_SOURCE_ANSWER?result_add_source_answer(dest,a->subject,a->value,a->origin,a->document):result_add(dest,a->kind,a->subject,a->relation,a->value,a->origin,a->supplied)))return false;
    }
    return true;
}
bool result_copy(ResultSet *dest,const ResultSet *src){
    *dest=(ResultSet){0};if(!src)return true;dest->complete=src->complete;
    for(size_t i=0;i<src->n;i++){
        const ResultItem *a=&src->items[i];
        if(!(a->kind==RESULT_SOURCE_ANSWER?result_add_source_answer(dest,a->subject,a->value,a->origin,a->document):
              result_add(dest,a->kind,a->subject,a->relation,a->value,a->origin,a->supplied))){
            result_free(dest);return false;
        }
    }
    return true;
}
void task_archive_free(TaskArchive *a){
    for(size_t i=0;i<a->n;i++){TaskRecord *r=&a->records[i];free(r->text);result_free(&r->result);content_material_free(r->material);}
    *a=(TaskArchive){0};
}
#define TASK_ARCHIVE_BYTES (4u*CHAT_DOCUMENT_MAX)
bool task_archive_record(TaskArchive *a,TaskState state,const char *text,const ResultSet *result,const ContentMaterial *material,bool document){
    if(a->n==TASK_MAX)return false;
    TaskRecord *r=&a->records[a->n++];r->state=state;r->document=document;
    if(state!=TASK_DONE||!text||!*text)return true;
    size_t bytes=strlen(text);
    if(bytes>TASK_ARCHIVE_BYTES)return true;
    if(result&&result->complete)for(size_t i=0;i<result->n;i++){
        const ResultItem *x=&result->items[i];const char *const fields[]={x->subject,x->relation,x->value,x->origin,x->document};
        for(size_t j=0;j<sizeof fields/sizeof *fields;j++){
            size_t n=fields[j]?strlen(fields[j]):0;if(n>TASK_ARCHIVE_BYTES-bytes)return true;bytes+=n;
        }
    }
    if(bytes>TASK_ARCHIVE_BYTES-a->bytes)return true;
    r->text=chat_dup(text);if(!r->text)return false;
    if(result&&result->complete&&!result_copy(&r->result,result))return false;
    if(document&&!content_material_clone(material,&r->material))return false;
    a->bytes+=bytes;r->available=true;return true;
}
bool task_archive_mask(const TaskArchive *a,const TaskSelection *selection,TaskMask *mask){
    if(!task_selection_mask(selection,a->n,mask))return false;
    for(size_t i=0;i<a->n;i++)if(*mask&(UINT32_C(1)<<i)){
        if(selection->all&&a->records[i].state==TASK_NOT_APPLICABLE){*mask&=~(UINT32_C(1)<<i);continue;}
        if(a->records[i].state!=TASK_DONE||!a->records[i].available)return false;
    }
    return *mask!=0;
}
bool task_archive_material(const TaskArchive *a,const TaskSelection *selection,bool english,char **source,const ContentMaterial **material){
    *source=NULL;*material=NULL;TaskMask mask=0;if(!task_archive_mask(a,selection,&mask))return true;
    ChatBuf b={0};bool multi=(mask&(mask-1))!=0,ok=true;
    for(size_t i=0;i<a->n&&ok;i++)if(mask&(UINT32_C(1)<<i)){
        const TaskRecord *r=&a->records[i];char *typed=NULL;
        if(r->result.complete&&r->result.n)ok=result_material(&r->result,english,&typed);
        const char *text=typed?typed:r->text;
        if(ok&&multi){if(b.n)ok=cb_add(&b,"\n\n");if(ok)ok=cb_fmt(&b,english?"Step %zu:\n":"工程 %zu：\n",i+1);}
        if(ok)ok=cb_add(&b,text);
        if(ok&&!multi&&!typed)*material=r->material;
        free(typed);
    }
    if(ok&&b.n&&b.n<=CHAT_DOCUMENT_MAX){*source=cb_take(&b);ok=*source!=NULL;}
    free(b.s);return ok;
}

/* Named documents are explicit owners and independent from session facts.
   Names can be quoted; unquoted names are the complete remaining span. */
void named_draft_request_free(NamedDraftRequest *r){free(r->name);*r=(NamedDraftRequest){0};}
static void nd_free(NamedDraft *d){free(d->name);for(size_t i=0;i<d->n;i++){free(d->versions[i]);content_material_free(d->materials[i]);}*d=(NamedDraft){0};}
void named_drafts_free(NamedDrafts *d){for(size_t i=0;i<d->n;i++)nd_free(&d->items[i]);*d=(NamedDrafts){0};}
size_t named_draft_find(const NamedDrafts *d,const char *name){for(size_t i=0;i<d->n;i++)if(chat_equal(d->items[i].name,name))return i;return SIZE_MAX;}
const char *named_draft_version(const NamedDraft *d,size_t revision){
    if(!d->n)return NULL;
    if(!revision)return d->versions[d->n-1];
    if(revision>d->revision||revision<=d->revision-d->n)return NULL;
    return d->versions[revision-(d->revision-d->n)-1];
}
const ContentMaterial *named_draft_material(const NamedDraft *d,size_t revision){
    if(!named_draft_version(d,revision))return NULL;
    return d->materials[revision?revision-(d->revision-d->n)-1:d->n-1];
}
static bool nd_push(NamedDraft *d,const char *text,const ContentMaterial *material){
    if(d->n&&!strcmp(d->versions[d->n-1],text)&&form_snapshot_equal(content_material_form(d->materials[d->n-1]),content_material_form(material)))return true;
    if(d->revision==SIZE_MAX)return false;
    char *copy=chat_dup(text);ContentMaterial *snapshot=NULL;
    if(!copy||!content_material_clone(material,&snapshot)){free(copy);return false;}
    if(d->n==NAMED_DRAFT_VERSIONS){
        free(d->versions[0]);content_material_free(d->materials[0]);
        memmove(d->versions,d->versions+1,(d->n-1)*sizeof(*d->versions));
        memmove(d->materials,d->materials+1,(d->n-1)*sizeof(*d->materials));d->n--;
    }
    d->versions[d->n]=copy;d->materials[d->n++]=snapshot;d->revision++;return true;
}
bool named_draft_save(NamedDrafts *d,const char *name,const char *text,const ContentMaterial *material){
    if(!name||!*name||!text||!*text||strlen(text)>CHAT_DOCUMENT_MAX)return false;
    size_t i=named_draft_find(d,name);
    if(i==SIZE_MAX){
        if(d->n>=NAMED_DRAFT_MAX)return false;
        i=d->n;d->items[i].name=chat_dup(name);
        if(!d->items[i].name||!nd_push(&d->items[i],text,material)){nd_free(&d->items[i]);return false;}
        d->n++;
    }else if(!nd_push(&d->items[i],text,material))return false;
    d->active=i;d->active_valid=true;return true;
}
bool named_draft_commit(NamedDrafts *d,char **working,ContentMaterial **working_material,const char *text,bool update,ContentMaterial **pending){
    char *copy=chat_dup(text);if(!copy)return false;
    bool unchanged=*working&&!strcmp(*working,text);
    const ContentMaterial *material=*pending?*pending:unchanged?*working_material:NULL;
    if(update&&d->active_valid){
        if(d->active>=d->n||!nd_push(&d->items[d->active],text,material)){free(copy);return false;}
    }else d->active_valid=false;
    if(*pending||!unchanged){content_material_free(*working_material);*working_material=*pending;*pending=NULL;}
    free(*working);*working=copy;return true;
}
void named_draft_delete(NamedDrafts *d,size_t index){
    if(index>=d->n)return;
    nd_free(&d->items[index]);memmove(d->items+index,d->items+index+1,(d->n-index-1)*sizeof(*d->items));d->n--;
    d->items[d->n]=(NamedDraft){0};
    if(d->active_valid){if(d->active==index)d->active_valid=false;else if(d->active>index)d->active--;}
}
bool named_draft_parse(const char *input,NamedDraftRequest *r){
    *r=(NamedDraftRequest){0};char *v=chat_trim(input);if(!v)return false;finish(v);
    const char *s=polite(v);r->english=chat_is_english(s);
    if(chat_equal(s,"list named drafts")||chat_equal(s,"show saved drafts")||chat_equal(s,"保存した下書きの一覧を表示して")){
        r->op=ND_LIST;r->valid=true;free(v);return true;
    }
    static const struct {const char *prefix;NamedDraftOp op;} prefixes[]={
        {"save the draft as ",ND_SAVE},{"save this draft as ",ND_SAVE},{"save the document as ",ND_SAVE},
        {"select draft named ",ND_SELECT},{"open draft named ",ND_SELECT},{"select document named ",ND_SELECT},
        {"show draft named ",ND_SHOW},{"show document named ",ND_SHOW},
        {"restore draft named ",ND_RESTORE},{"delete draft named ",ND_DELETE},
        {"下書きを保存：",ND_SAVE},{"下書きを保存:",ND_SAVE},
        {"下書きを選択：",ND_SELECT},{"下書きを選択:",ND_SELECT},
        {"下書きを表示：",ND_SHOW},{"下書きを表示:",ND_SHOW},
        {"下書きを復元：",ND_RESTORE},{"下書きを復元:",ND_RESTORE},
        {"下書きを削除：",ND_DELETE},{"下書きを削除:",ND_DELETE}
    };
    const char *a=NULL;for(size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);i++)if(at(s,prefixes[i].prefix)){
        a=s+strlen(prefixes[i].prefix);r->op=prefixes[i].op;break;
    }
    const char *z=NULL;
    if(!a&&at(s,"下書きを「")){
        const char *tail=strstr(s+strlen("下書きを「"),"」として保存して");
        if(tail&&!tail[strlen("」として保存して")]){a=s+strlen("下書きを「");z=tail;r->op=ND_SAVE;}
    }
    if(!a){free(v);return true;}
    const char *tail=NULL;
    if(!z){
        const char *const open[]={"\"","「","『"},*const close[]={"\"","」","』"};
        for(size_t i=0;i<3;i++)if(at(a,open[i])){a+=strlen(open[i]);z=strstr(a,close[i]);if(z)tail=z+strlen(close[i]);else{free(v);return true;}break;}
        if(!z){
            const char *mark=r->english?find(a," version "):find(a," 第");
            if(mark){z=mark;tail=mark;}else z=a+strlen(a);
        }
    }
    r->name=span(a,z);if(!r->name){free(v);return false;}
    bool valid=*r->name&&strlen(r->name)<=128&&!strpbrk(r->name,"\r\n:\";")&&!strstr(r->name,"：")&&!strstr(r->name,"「")&&!strstr(r->name,"」");
    if(tail&&*tail){
        while(isspace((unsigned char)*tail))tail++;
        if(at(tail,"version "))tail+=8;else if(at(tail,"第"))tail+=3;else valid=false;
        char *end=NULL;unsigned long num=strtoul(tail,&end,10);
        if(end==tail||!num||num>1000000000ul||(*end&&strcmp(end,"版")))valid=false;
        else r->revision=(size_t)num;
    }
    if(r->revision&&r->op!=ND_SHOW&&r->op!=ND_RESTORE)valid=false;
    if(r->op==ND_RESTORE&&!r->revision)valid=false;
    r->valid=valid;free(v);return true;
}
