/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_plan.h"
typedef enum {BLOCK_MISSING,BLOCK_LIMIT,BLOCK_FAILURE,BLOCK_UNCERTAIN} BlockKind;
typedef struct {char *goal,*block,*resource;const char *goal_doc,*block_doc;BlockKind kind;bool english;} Situation;
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool ends(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool any(const char *s,const char *const *p,size_t n){for(size_t i=0;i<n;i++)if(loc(s,p[i]))return true;return false;}
static char *span(const char *a,const char *b){if(!b||b<a)return NULL;char *r=chat_slice(a,(size_t)(b-a));if(!r)return NULL;char *v=chat_trim(r);free(r);return v;}
static void release(Situation *s){free(s->goal);free(s->block);free(s->resource);}
static bool ask(const char *s,bool en){
    const char *const j[]={"どうすればいい","どうしたらいい","何から始め","何をすればいい","どう進め","どうしよう","どうしたらよい"};
    const char *const e[]={"what should i do","how should i proceed","where should i start","what do i do","how can i proceed"};
    return en?any(s,e,sizeof(e)/sizeof(*e)):any(s,j,sizeof(j)/sizeof(*j));
}
static bool goal(const char *raw,bool en,char **value){
    *value=NULL;char *s=meaning_key(raw);if(!s)return false;
    const char *a=s,*z=s+strlen(s);
    if(en){
        const char *const words[]={"i want to ","i need to ","i'm trying to ","i plan to ","i have to ","my goal is to ","we need to ","we want to "};
        bool found=false;for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(at(a,words[i])){a+=strlen(words[i]);found=true;break;}
        if(!found){free(s);return true;}
        if(at(a,"not ")||loc(a," but ")||loc(a," because ")){free(s);return true;}
    }else{
        const char *const lead[]={"私は","僕は","俺は","自分は","できれば","私の目標は"};
        for(size_t i=0;i<sizeof(lead)/sizeof(*lead);i++)if(at(a,lead[i])){a+=strlen(lead[i]);break;}
        const char *const finish[]={"たいと思っている","たいと思う","たいんだ","たいのだ","たい","必要がある","つもりだ","なければならない"};
        bool found=false;for(size_t i=0;i<sizeof(finish)/sizeof(*finish);i++)if(ends(s,finish[i])){found=true;break;}
        if(!found||loc(a,"たくない")||loc(a,"したいが")){free(s);return true;}
    }
    if(z>a&&z-a<=300)*value=span(a,z);
    free(s);return true;
}
static bool block(const char *raw,bool en,char **content,char **resource,BlockKind *kind){
    *content=*resource=NULL;char *s=meaning_key(raw);if(!s)return false;
    const char *a=s,*z=NULL;
    if(en){
        const char *const conjunction[]={"but ","however, ","however ","the problem is that "};
        for(size_t i=0;i<sizeof(conjunction)/sizeof(*conjunction);i++)if(at(a,conjunction[i])){a+=strlen(conjunction[i]);break;}
        const char *const missing[]={"i don't have ","i do not have ","we don't have ","i lack ","we lack ","there is no ","we need more ","i need more "};
        const char *const failure[]={"i can't ","i cannot ","we cannot ","i couldn't ","it failed","it doesn't work","i'm unable to "};
        const char *const limit[]={"i only have ","we only have ","i have limited ","the deadline is ","there isn't enough ","there is not enough "};
        const char *const uncertain[]={"i don't know ","i do not know ","i'm not sure ","i am not sure "};
        for(size_t i=0;i<sizeof(missing)/sizeof(*missing);i++)if(at(a,missing[i])){*kind=BLOCK_MISSING;z=a+strlen(missing[i]);break;}
        if(!z)for(size_t i=0;i<sizeof(limit)/sizeof(*limit);i++)if(at(a,limit[i])){*kind=BLOCK_LIMIT;z=a+strlen(limit[i]);break;}
        if(!z)for(size_t i=0;i<sizeof(failure)/sizeof(*failure);i++)if(at(a,failure[i])){*kind=BLOCK_FAILURE;z=a+strlen(failure[i]);break;}
        if(!z)for(size_t i=0;i<sizeof(uncertain)/sizeof(*uncertain);i++)if(at(a,uncertain[i])){*kind=BLOCK_UNCERTAIN;z=a+strlen(uncertain[i]);break;}
        if(z&&*z)*resource=chat_dup(z);
    }else{
        const char *const conjunction[]={"しかし","でも","ただ","ところが","問題は"};
        for(size_t i=0;i<sizeof(conjunction)/sizeof(*conjunction);i++)if(at(a,conjunction[i])){a+=strlen(conjunction[i]);while(at(a,"、")||*a==' ')a+=at(a,"、")?3:1;break;}
        const char *const suffix[]={"が足りない","が不足している","が不足","が無い","がない","が見つからない","しかない","に間に合わない","が限られている","ができない","できない","が壊れた","が失敗した","が分からない","がわからない","か分からない","か判断できない"};
        for(size_t i=0;i<sizeof(suffix)/sizeof(*suffix);i++)if(ends(a,suffix[i])){
            z=a+strlen(a)-strlen(suffix[i]);*kind=i<6?BLOCK_MISSING:i<9?BLOCK_LIMIT:i<13?BLOCK_FAILURE:BLOCK_UNCERTAIN;
            if(z>a)*resource=span(a,z);
            break;
        }
    }
    if(*resource&&**resource&&strlen(*resource)<=300)*content=chat_dup(a);
    if(!*content){free(*resource);*resource=NULL;}
    free(s);return true;
}
static bool consider(Situation *s,const char *raw,const char *doc,bool allow_goal,bool allow_block){
    if(allow_goal&&!s->goal){if(!goal(raw,s->english,&s->goal))return false;if(s->goal)s->goal_doc=doc;}
    if(allow_block&&!s->block){if(!block(raw,s->english,&s->block,&s->resource,&s->kind))return false;if(s->block)s->block_doc=doc;}
    return true;
}
enum {S_OBSTACLE=1u,S_TESTED=2u,S_RESOURCE=4u,S_ALT=8u,S_ACTION=16u,S_GOAL=32u};
static bool step(ChatBuf *b,const Situation *s,unsigned label){
    const char *r=s->resource;bool en=s->english;
    switch(label){
    case 0:
        if(s->kind==BLOCK_MISSING)return cb_fmt(b,en?"First, determine what you need from %s and which parts are essential to achieve the goal.":"まず%sの何が不足しているかを具体化し、目的に必要な最低量・最低条件を確認しましょう。",r);
        if(s->kind==BLOCK_LIMIT)return cb_fmt(b,en?"First, establish the actual limit on %s and the minimum conditions the goal requires.":"まず%sに関する実際の制限と、目的の成立に最低限必要な条件を確かめましょう。",r);
        if(s->kind==BLOCK_FAILURE)return cb_fmt(b,en?"First, isolate where the attempt involving %s fails. Check prerequisites and the last successful step before changing anything.":"まず%sに関する処理がどこで成立しなくなるか、前提条件と最後に成功した段階を切り分けましょう。",r);
        return cb_fmt(b,en?"First, turn the uncertainty about %s into one or more questions that can actually be answered.":"まず%sについて分からない点を、確認できる具体的な問いに分解しましょう。",r);
    case 1:
        return cb_fmt(b,s->kind==BLOCK_MISSING?(en?"If you can obtain %s, do that before committing to the rest of the work.":"不足している%sを確保できるなら、残りの作業に着手する前に確保します。"):(en?"If the restriction involving %s can be removed or satisfied, address it before committing to the next step.":"%sに関する制約を解消または満たせるなら、次の工程へ進む前に対処します。"),r);
    case 2:
        return cb_fmt(b,en?"If that is not feasible, check whether a substitute for %s or a reduced scope can still meet your original objective. Do not silently change the objective.":"それができない場合は、%sの代替手段か、目的を変えずに作業範囲を絞る方法が成立するかを確認します。",r);
    case 3:
        return cb_add(b,en?"Then take the smallest concrete step that still advances the goal; keep the rest conditional on its result.":"その条件が成立した経路で、目的に近づく最小の作業から実行し、その結果を見て次へ進みましょう。");
    case 4:
        return cb_add(b,en?"Finally, verify whether that step actually made the goal achievable rather than merely removing one apparent obstacle.":"最後に、障害を一つ取り除いただけでなく、目的の達成条件が本当に満たされたか確認します。");
    }return false;
}
bool goalplan_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *out){
    (void)k;*out=(MeaningAnswer){0};Situation s={0};s.english=chat_is_english(input);out->english=s.english;
    if(!ask(input,s.english)||strpbrk(input,"\"")||loc(input,"「")||loc(input,"『")||loc(input,"資料:")||loc(input,"Text:"))return true;
    char *parts[64]={0};size_t n=lang_sentences(input,parts,64);bool ok=true;
    /* Read the current utterance first, including a goal and an obstacle
       connected within one contrast sentence. */
    for(size_t i=0;i<n&&ok;i++){
        const char *p=parts[i],*split=s.english?loc(p," but "):loc(p,"けど");
        if(!split&&!s.english)split=loc(p,"が、");
        if(split){
            char *left=span(p,split);if(!left){ok=false;break;}
            ok=consider(&s,left,input,true,false)&&consider(&s,split+(s.english?5:at(split,"けど")?6:6),input,false,true);free(left);
        }else if(!ask(p,s.english))ok=consider(&s,p,input,true,true);
    }
    /* Prefer a single explicit contrast, not unrelated distant statements.
       Otherwise require adjacency (one goal and following obstacle). */
    size_t goal_turn=0,block_turn=0;
    for(size_t i=g->count;i>0&&ok&&(!s.goal||!s.block);i--){
        const MeaningRecord *r=&g->records[i-1];if(r->withdrawn||r->english!=s.english||g->turn-r->turn>6)continue;
        bool had_goal=s.goal!=NULL,had_block=s.block!=NULL;
        if(r->relation==ME_CONTRAST&&r->right)
            ok=consider(&s,r->left,r->source,true,false)&&consider(&s,r->right,r->source,false,true);
        else if(r->relation==ME_ASSERT||r->relation==ME_POSITION)ok=consider(&s,r->source,r->source,true,true);
        if(!had_goal&&s.goal)goal_turn=r->turn;
        if(!had_block&&s.block)block_turn=r->turn;
    }
    if(!ok||!s.goal||!s.block||(goal_turn&&block_turn&&(block_turn<goal_turn||block_turn-goal_turn>2)))goto done;
    /* Two conditional branches share the same goal and verification, rather
       than treating the guessed availability of a resource as a fact. */
    const MdPlanAction actions[]={{0,0,S_OBSTACLE|S_TESTED,0,0},{S_TESTED,0,S_RESOURCE,0,1},{S_TESTED,0,S_ALT,0,2},{S_RESOURCE,0,S_ACTION,0,3},{S_ALT,0,S_ACTION,0,3},{S_ACTION,0,S_GOAL,0,4}};
    MdPlanPath direct={0},alternative={0};ok=plan_solve(0,S_GOAL,S_ALT,actions,6,&direct)&&plan_solve(0,S_GOAL,S_RESOURCE,actions,6,&alternative);
    if(ok&&direct.found&&alternative.found){
        ChatBuf b={0},doc={0};out->handled=true;
        ok=cb_fmt(&b,s.english?"Your objective is to %s, but the obstacle you identified is that %s. I would deal with that dependency first.":"%sという目的に対して、現時点の障害は%sという点ですね。目的を変える前に、この依存関係から処理します。",s.goal,s.block);
        for(size_t i=0;i<direct.count&&ok;i++){
            unsigned a=direct.actions[i];ok=cb_add(&b,"\n\n")&&step(&b,&s,a);
            if(ok&&a==1){for(size_t j=0;j<alternative.count;j++)if(alternative.actions[j]==2){ok=cb_add(&b,"\n")&&step(&b,&s,2);break;}}
        }
        if(ok)ok=cb_fmt(&doc,"%s\n%s\n%s",s.goal_doc,s.block_doc,input)&&meaning_answer_add(out,&b,&doc);
        free(b.s);free(doc.s);out->complete=out->count>0&&!out->truncated;
    }
done:
    for(size_t i=0;i<n;i++)free(parts[i]);
    release(&s);if(!ok)meaning_answer_free(out);return ok;
}
