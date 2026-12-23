/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_plan.h"

/* Span grammar: author intent, topic, audience and requested relations are
 * independent. The literal input is never treated as source evidence. */
static bool at(const char *s,const char *prefix){
    for(;*prefix;prefix++,s++)if(!*s||tolower((unsigned char)*s)!=tolower((unsigned char)*prefix))return false;
    return true;
}
static const char *loc(const char *s,const char *needle){
    for(;*s;s++)if(at(s,needle))return s;
    return NULL;
}
static bool ends(const char *s,const char *tail){
    size_t n=strlen(s),m=strlen(tail);return n>=m&&at(s+n-m,tail);
}
static void trim_end(char *s){
    const char *const marks[]={".","?","!","。","？","！",",","、"," "};
    bool change=true;while(change){change=false;for(size_t i=0;i<sizeof marks/sizeof *marks;i++)if(ends(s,marks[i])){
        s[strlen(s)-strlen(marks[i])]=0;change=true;break;
    }}
}
static char *part(const char *a,const char *z){
    char *s=chat_slice(a,(size_t)(z-a));if(!s)return NULL;
    char *t=chat_trim(s);free(s);if(t)trim_end(t);return t;
}
static const char *first(const char *a,const char *const *needles,size_t n,size_t *which){
    const char *out=NULL;for(size_t i=0;i<n;i++){const char *x=loc(a,needles[i]);if(x&&(!out||x<out)){out=x;*which=i;}}
    return out;
}
void writeplan_free(WritePlan *p){
    free(p->topic);free(p->audience);for(size_t i=0;i<p->count;i++)free(p->axes[i]);*p=(WritePlan){0};
}
static bool axes(WritePlan *p,const char *a,const char *end){
    const char *const en[]={","," and "};
    const char *const ja[]={"、","，","と","および","及び"};
    const char *const *sep=p->english?en:ja;size_t n=p->english?sizeof en/sizeof *en:sizeof ja/sizeof *ja;
    while(a<end){
        while(a<end&&isspace((unsigned char)*a))a++;
        if(p->english&&at(a,"and "))a+=4;
        if(a>=end){p->valid=false;return true;}
        size_t which=0;const char *z=first(a,sep,n,&which);if(!z||z>=end)z=end;
        if(p->count==WRITE_AXES){p->valid=false;return true;}
        char *axis=part(a,z);if(!axis)return false;
        if(p->english&&at(axis,"its "))memmove(axis,axis+4,strlen(axis+4)+1);
        if(p->english&&at(axis,"the "))memmove(axis,axis+4,strlen(axis+4)+1);
        if(!*axis||strlen(axis)>128){free(axis);p->valid=false;return true;}
        for(size_t i=0;i<p->count;i++)if(chat_equal(axis,p->axes[i]))p->valid=false;
        p->axes[p->count++]=axis;
        if(z==end)break;
        a=z+strlen(sep[which]);
    }
    if(!p->count)p->valid=false;
    return true;
}
static bool audience_supported(const char *a){
    return !a||chat_equal(a,"beginners")||chat_equal(a,"a beginner")||chat_equal(a,"general readers")||
        chat_equal(a,"non-specialists")||chat_equal(a,"初心者")||chat_equal(a,"一般読者")||chat_equal(a,"非専門家");
}
static bool scoped_topic(const char *s){
    return s&&*s&&strlen(s)<=384&&!strpbrk(s,"\r\n:\";")&&!chat_contains(s,"「")&&!chat_contains(s,"『");
}
static bool extra_controls(const char *s){
    const char *const controls[]={" without "," do not "," must "," mustn't "," never "," except "," in the style of "," using "," based on "," from the "," according to "," set in "," with "," only "," not "," exactly "," at least "," at most "," by "," because "," under "," unless ","禁止","以外","ただし","条件","に基づ","を用い","しない","せず","必ず"};
    for(size_t i=0;i<sizeof controls/sizeof *controls;i++)if(chat_contains(s,controls[i]))return true;
    return false;
}
static bool parse_en(char *s,WritePlan *p){
    const char *a=s,*end=s+strlen(s);
    const char *const commands[]={"could you please ","could you ","please ","can you "};
    for(size_t i=0;i<sizeof commands/sizeof *commands;i++)if(at(a,commands[i])){a+=strlen(commands[i]);break;}
    const char *const work[]={"write ","draft ","compose ","create ","prepare "};
    for(size_t i=0;i<sizeof work/sizeof *work;i++)if(at(a,work[i])){p->document=true;a+=strlen(work[i]);break;}
    bool explain=false;
    if(!p->document){if(at(a,"explain ")){explain=true;a+=8;}else if(at(a,"describe ")){explain=true;a+=9;}else return true;}
    else {
        if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;
        if(at(a,"short "))a+=6;else if(at(a,"brief "))a+=6;
        const char *const genres[]={"article ","report ","overview ","explanation ","guide ","essay ","poem ","dialogue ","conversation ","plan ","action plan ","proposal "};
        size_t g=0;for(;g<sizeof genres/sizeof *genres;g++)if(at(a,genres[g]))break;
        if(g==sizeof genres/sizeof *genres)return true;
        a+=strlen(genres[g]);
        p->kind=g<6?WP_EXPOSITION:g==6?WP_POEM:g<9?WP_DIALOGUE:WP_PLAN;
        const char *const prep[]={"about ","on ","of ","regarding ","to ","for "};
        size_t k=0;for(;k<sizeof prep/sizeof *prep;k++)if(at(a,prep[k]))break;
        if(k==sizeof prep/sizeof *prep){p->kind=WP_NONE;return true;}
        if(p->kind!=WP_PLAN&&k>=4){p->kind=WP_NONE;return true;}
        a+=strlen(prep[k]);
    }
    if(explain)p->kind=WP_EXPOSITION;
    const char *const facet[]={" covering "," including "," addressing "," focusing on "};
    size_t which=0;const char *z=first(a,facet,sizeof facet/sizeof *facet,&which);
    /* Existing general topical exposition remains the fallback. */
    if(p->kind==WP_EXPOSITION&&!z){p->kind=WP_NONE;return true;}
    p->handled=true;p->valid=true;
    const char *topic_end=z?z:end;
    const char *aud=loc(a," for ");if(aud&&p->kind!=WP_PLAN){
        const char *aud_end=(z&&aud<z)?z:end;
        p->audience=part(aud+5,aud_end);if(!p->audience)return false;
        if(aud<topic_end)topic_end=aud;
    }
    if(z){
        const char *axis_end=aud&&aud>z?aud:end;
        if(p->kind!=WP_EXPOSITION)p->valid=false;
        else if(!axes(p,z+strlen(facet[which]),axis_end))return false;
    }
    if(at(a,"the ")&&p->kind==WP_EXPOSITION)a+=4;
    if(a>topic_end){p->valid=false;return true;}
    p->topic=part(a,topic_end);if(!p->topic)return false;
    if(!scoped_topic(p->topic)||!audience_supported(p->audience)||extra_controls(p->topic))p->valid=false;
    for(size_t i=0;i<p->count;i++)if(extra_controls(p->axes[i]))p->valid=false;
    return true;
}
static bool parse_ja(char *s,WritePlan *p){
    const char *end=s+strlen(s);
    const char *const endings[]={"についての詩を書いて","の詩を書いて","についての対話を書いて","についての会話を書いて","ための計画書を書いて","ための計画を作って","についての計画書を書いて"};
    for(size_t i=0;i<sizeof endings/sizeof *endings;i++)if(ends(s,endings[i])){
        p->handled=p->valid=p->document=true;p->kind=i<2?WP_POEM:i<4?WP_DIALOGUE:WP_PLAN;
        p->topic=part(s,end-strlen(endings[i]));if(!p->topic)return false;
        p->valid=scoped_topic(p->topic)&&!extra_controls(p->topic);return true;
    }
    const char *const fin[]={"含めて説明して","含めて解説して","含めて記事を書いて","含めて解説を書いて","含めて説明文を書いて","含めて報告書を書いて"};
    size_t f=0;for(;f<sizeof fin/sizeof *fin;f++)if(ends(s,fin[f]))break;
    const char *about=loc(s,"について"),*begin=NULL,*axis_end=NULL,*topic_end=NULL;
    const char *topic_start=s;
    if(f<sizeof fin/sizeof *fin&&about){begin=about+strlen("について");if(at(begin,"、"))begin+=strlen("、");axis_end=end-strlen(fin[f]);topic_end=about;p->document=f>=2;}
    else {
        const char *lead=loc(s,"を含めて、");
        const char *const tail[]={"について説明して","について解説して","についての記事を書いて","についての解説を書いて","についての報告書を書いて"};
        size_t i=0;for(;i<sizeof tail/sizeof *tail;i++)if(ends(s,tail[i]))break;
        if(!lead||i==sizeof tail/sizeof *tail)return true;
        begin=s;axis_end=lead;topic_start=lead+strlen("を含めて、");topic_end=end-strlen(tail[i]);p->document=i>=2;
    }
    p->handled=p->valid=true;p->kind=WP_EXPOSITION;
    if(begin>=axis_end||topic_start>=topic_end){p->valid=false;return true;}
    if((size_t)(axis_end-begin)>=strlen("を")&&!strncmp(axis_end-strlen("を"),"を",strlen("を")))axis_end-=strlen("を");
    const char *const aud[]={"初心者向けに","一般読者向けに","非専門家向けに"};
    for(size_t i=0;i<sizeof aud/sizeof *aud;i++)if(at(begin,aud[i])){
        p->audience=part(begin,begin+strlen(aud[i])-strlen("向けに"));if(!p->audience)return false;
        begin+=strlen(aud[i]);if(at(begin,"、"))begin+=strlen("、");break;
    }
    p->topic=part(topic_start,topic_end);if(!p->topic)return false;
    if(!axes(p,begin,axis_end))return false;
    if(!scoped_topic(p->topic)||extra_controls(p->topic)||!audience_supported(p->audience))p->valid=false;
    for(size_t i=0;i<p->count;i++)if(extra_controls(p->axes[i]))p->valid=false;
    return true;
}
bool writeplan_parse(const char *input,WritePlan *p){
    *p=(WritePlan){0};
    if(strlen(input)>CHAT_QUERY_MAX||strpbrk(input,"\r\n")||chat_contains(input,"Notes:")||chat_contains(input,"資料:"))return true;
    p->english=chat_is_english(input);char *s=chat_trim(input);if(!s)return false;
    trim_end(s);
    bool ok=p->english?parse_en(s,p):parse_ja(s,p);free(s);return ok;
}
const char *writeplan_relation(const Knowledge *k,const char *axis){
    const char *canonical=kb_alias(k,"relation",axis);
    if(!chat_equal(canonical,axis))return canonical;
    static const struct {const char *alias,*relation;} map[]={
        {"what it is","definition"},{"meaning","definition"},{"定義","definition"},{"classification","is_a"},{"category","is_a"},{"broader concepts","is_a"},{"分類","is_a"},{"上位概念","is_a"},
        {"mechanism","principle"},{"working principle","principle"},{"how it works","principle"},{"動作原理","principle"},
        {"inputs","input"},{"outputs","output"},{"用途","use"},{"uses","use"},{"applications","use"},
        {"example","example"},{"examples","example"},{"具体例","example"},{"benefits","benefit"},{"advantages","benefit"},{"利点","benefit"},
        {"limitations","limitation"},{"drawbacks","limitation"},{"欠点","limitation"},{"制約","limitation"},{"risks","risk"},{"危険性","risk"},
        {"costs","cost"},{"費用","cost"},{"history","history"},{"歴史","history"},{"components","composition"},{"構成要素","composition"}
    };
    for(size_t i=0;i<sizeof map/sizeof *map;i++)if(chat_equal(axis,map[i].alias))return map[i].relation;
    return canonical; /* no assumed equivalence for arbitrary facets */
}
/* Generation uses theme or action as an explicit operand. Creative scenes
 * are imaginary; they add no facts to the knowledge or conversation graph. */
static unsigned motif(const char *s){
    unsigned v=2166136261u;for(;*s;s++){v^=(unsigned char)*s;v*=16777619u;}return v%3u;
}
static bool poem(const WritePlan *p,ChatBuf *b){
    static const char *const en[][4]={
        {"%s, an answer folded in the dawn,\n","the window holds a silence made of light,\n","one shadow slips across the waking floor,\n","and what was distant learns to stay in sight."},
        {"%s, a word the evening cannot keep,\n","the rain writes little circles on the stone,\n","each circle opens slowly into space,\n","and quiet gives the nameless things a home."},
        {"%s, a lantern at the edge of night,\n","the river takes the colors of the sky,\n","a single leaf goes turning with the flow,\n","and even stillness finds a way to fly."}
    };
    static const char *const ja[][4]={
        {"%s、夜明けに折りたたんだ答え\n","窓辺の沈黙は淡い光を抱き\n","目覚める床をひとつの影が渡る\n","遠かったものが、いま目の前にある"},
        {"%s、夕暮れがしまいきれない言葉\n","雨は石の上に小さな輪を描く\n","輪はやがて互いの境をほどき\n","名もないものに静けさが宿る"},
        {"%s、夜のふちに灯る明かり\n","川は空の色をゆっくり運ぶ\n","一枚の葉が流れの中で回り\n","止まった心にも風が届く"}
    };
    unsigned i=motif(p->topic);const char *const *line=p->english?en[i]:ja[i];
    return cb_fmt(b,line[0],p->topic)&&cb_add(b,line[1])&&cb_add(b,line[2])&&cb_add(b,line[3]);
}
static bool dialogue(const WritePlan *p,ChatBuf *b){
    if(p->english)return cb_fmt(b,"A: When you mention %s, what matters most to you?\nB: I want us to understand what we mean before deciding anything.\nA: Then let's begin with an example and see where our views differ.\nB: Good. We'll keep the points we agree on separate from those we still need to examine.",p->topic);
    return cb_fmt(b,"A「%sのことで、一番大切にしたいのは何？」\nB「結論を出す前に、互いが何を指しているのかを確かめたい」\nA「じゃあ、具体例から始めて、見方が違うところを探そう」\nB「いいね。一致した点と、まだ考えるべき点を分けておこう」",p->topic);
}
static bool proposal(const WritePlan *p,ChatBuf *b,ChatBuf *proof){
    enum {SCOPE=1,BASE=2,OPTIONS=4,CHOSEN=8,TRIED=16,VERIFIED=32};
    const MdPlanAction acts[]={{0,0,SCOPE,0,0},{SCOPE,0,BASE,0,1},{BASE,0,OPTIONS,0,2},{OPTIONS,0,CHOSEN,0,3},{CHOSEN,0,TRIED,0,4},{TRIED,0,VERIFIED,0,5}};
    MdPlanPath path={0};if(!plan_solve(0,VERIFIED,0,acts,sizeof acts/sizeof *acts,&path)||!path.found)return false;
    static const char *const en[]={
        "Agree on the scope, owner and acceptance conditions for the goal. Record exclusions before committing resources.",
        "Observe the current state. Record available resources, constraints, relevant measurements and the starting point.",
        "Identify feasible approaches. Compare their effort, expected effect, dependencies and failure conditions.",
        "Select an approach only after comparing it with the acceptance conditions. Assign responsibility and agree on a checkpoint.",
        "Conduct a bounded trial within the agreed scope. Record results and deviations; stop on an unaccepted risk.",
        "Compare the observed outcome with the agreed acceptance conditions. If they are unmet, revise the approach or stop; do not declare completion."
    };
    static const char *const ja[]={
        "目標を適用する範囲、責任者、受入条件を合意する。資源投入前に対象外の条件も記録する。",
        "現状を観測し、利用可能な資源、制約、測定項目、初期状態を記録する。",
        "実行可能な複数の方法を挙げ、工数、期待効果、依存関係、失敗条件を比較する。",
        "受入条件との照合後に方法を選定し、責任者と確認時点を定める。",
        "合意した範囲内で試行し、結果・逸脱を記録する。未承認のリスクが発生した場合は停止する。",
        "観測結果と受入条件を照合する。不適合なら方法を修正するか停止し、完了とは判定しない。"
    };
    if(!cb_fmt(b,p->english?"# Proposed plan: %s\n\n":"# 計画案：%s\n\n",p->topic))return false;
    for(size_t i=0;i<path.count;i++){
        unsigned label=path.actions[i];if(label>=sizeof en/sizeof *en)return false;
        if(!cb_fmt(b,"%zu. %s\n",i+1,p->english?en[label]:ja[label]))return false;
    }
    return cb_add(b,p->english?"\nThis is a proposed sequence, not evidence of execution. Dates, resources and numerical acceptance thresholds require the owner's confirmation.":"\nこの文書は計画案であり、実行結果ではない。日程・資源・数値受入基準は責任者による確定を要する。")&&cb_fmt(proof,"; state-path=%zu; terminal-mask=%llu",path.count,(unsigned long long)path.states[path.count]);
}
bool writeplan_generate(const WritePlan *p,ChatBuf *out,ChatBuf *proof,bool *complete){
    *complete=false;if(!p->valid)return true;
    if(!cb_fmt(proof,"generation-kind=%d; scoped-topic=%s",(int)p->kind,p->topic))return false;
    bool ok=false;
    switch(p->kind){case WP_POEM:ok=poem(p,out);break;case WP_DIALOGUE:ok=dialogue(p,out);break;
        case WP_PLAN:ok=proposal(p,out,proof);break;default:return true;}
    *complete=ok;return ok;
}
