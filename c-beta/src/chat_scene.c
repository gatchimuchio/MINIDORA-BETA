/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_plan.h"
typedef enum {SC_FIRST,SC_DISAGREE,SC_REUNION,SC_COOPERATE,SC_DISCUSS,SC_APOLOGY} SceneKind;
typedef struct {char *a,*b,*topic,*event,*place;const char *sensory;bool en;SceneKind kind;} Scene;
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
static const char *loc(const char *s,const char *q){for(;*s;s++)if(at(s,q))return s;return NULL;}
static bool any(const char *s,const char *const *v,size_t n){for(size_t i=0;i<n;i++)if(loc(s,v[i]))return true;return false;}
static char *span(const char *a,const char *z){
    if(!a||!z||z<a)return NULL;
    char *r=chat_slice(a,(size_t)(z-a));if(!r)return NULL;char *s=chat_trim(r);free(r);return s;
}
static void release(Scene *s){free(s->a);free(s->b);free(s->topic);free(s->event);free(s->place);}
static const char *first(const char *s,const char *const *words,size_t n){
    const char *a=NULL;for(size_t i=0;i<n;i++){const char *v=loc(s,words[i]);if(v&&(!a||v<a))a=v;}return a;
}
static bool parse(Scene *s,const char *input){
    const char *a=input,*split=NULL,*event=NULL,*end=NULL;
    if(s->en){
        const char *const starts[]={"write ","create ","compose ","tell "};
        if(!any(a,starts,4)||(!loc(a,"scene")&&!loc(a,"story")&&!loc(a,"dialogue")))return false;
        a=loc(a," about ");if(a)a+=7;else{a=loc(input," between ");if(a)a+=9;}
        if(!a)return false;
        split=loc(a," and ");if(!split)return false;
        const char *const markers[]={" who "," disagree "," meet "," reunite "," discuss "," apologize "," cooperate "," work together "," talking "," talk "," argue "," see "};
        event=first(split+5,markers,sizeof(markers)/sizeof(*markers));if(!event)return false;
        s->a=span(a,split);s->b=span(split+5,event);
        if(at(event," who "))event+=5;else event++;
        end=input+strlen(input);while(end>event&&strchr(".!? ",end[-1]))end--;
    }else{
        const char *const endings[]={"場面を","会話を","シーンを","短編として","短編を書いて","物語を書いて"};
        end=first(input,endings,sizeof(endings)/sizeof(*endings));
        if(!end||(!loc(end,"書いて")&&!loc(end,"作って")&&!loc(end,"描いて")&&!loc(end,"生成して")))return false;
        const char *p=a;
        while((p=loc(p,"と"))&&p<end){
            /* 'こと' is nominalization, not participant coordination. */
            if(p>=a+3&&!memcmp(p-3,"こ",3)){p+=3;continue;}
            const char *g=loc(p+3,"が");
            if(g&&g<end){split=p;event=g;break;}p+=3;
        }
        if(!split||!event)return false;
        s->a=span(a,split);s->b=span(split+3,event);event+=3;
        const char *place=loc(event,"で");
        if(place&&place<end&&place-event<100&&place>event&&!loc(event,"では")){
            s->place=span(event,place);event=place+3;
        }
    }
    s->event=span(event,end);
    if(!s->a||!s->b||!s->event||!*s->a||!*s->b||!*s->event||strlen(s->a)>180||strlen(s->b)>180||strlen(s->event)>230)return false;
    /* Topic extraction and intent classification are separate from the
       participants. Unseen nouns are carried through unchanged. */
    const char *novel=s->en?loc(s->a," has never seen "):loc(s->a,"を見たことがない");
    if(novel){
        s->topic=s->en?chat_dup(novel+16):span(s->a,novel);s->kind=SC_FIRST;
        return s->topic&&*s->topic;
    }
    const char *const dispute[]={"disagree","argue","debate","口論","意見が","対立","言い争","議論"};
    const char *const reunion[]={"reunite","meet again","再会","久しぶり"};
    const char *const cooperate[]={"cooperate","work together","協力","手を貸","助け合","一緒に"};
    const char *const discuss[]={"discuss","talk","conversation","話す","語り合","会話","相談","話し合"};
    const char *const apology[]={"apologize","apologise","謝","仲直り","和解"};
    if(any(s->event,dispute,8))s->kind=SC_DISAGREE;
    else if(any(s->event,reunion,4))s->kind=SC_REUNION;
    else if(any(s->event,apology,5))s->kind=SC_APOLOGY;
    else if(any(s->event,cooperate,6))s->kind=SC_COOPERATE;
    else if(any(s->event,discuss,8))s->kind=SC_DISCUSS;
    else return false;
    const char *p=s->event,*z=NULL;
    if(s->en){p=loc(p," about ");if(p)p+=7;else if((p=loc(s->event," on ")))p+=4;else if((p=loc(s->event," to ")))p+=4;if(p)z=p+strlen(p);}
    else{z=loc(p,"について");if(!z)z=loc(p,"をめぐ");if(!z)z=loc(p,"のことで");if(!z&&s->kind==SC_COOPERATE)z=loc(p,"を");}
    if(p&&z&&p<z)s->topic=span(p,z);
    if(!s->topic)s->topic=chat_dup(s->en?"what brought them together":"今、二人が向き合っていること");
    return s->topic!=NULL;
}
enum {ST_SET=1u,ST_OPEN=2u,ST_RESPONSE=4u,ST_SHIFT=8u,ST_CLOSE=16u};
static bool turn(ChatBuf *b,const Scene *s,unsigned action){
    const char *a=s->a,*z=s->b,*t=s->topic;bool en=s->en;
    if(action==0){
        if(en){bool ok=cb_fmt(b,"%s and %s had a moment alone.",a,z);if(ok&&b->n&&(unsigned char)b->s[0]<128)b->s[0]=(char)toupper((unsigned char)b->s[0]);return ok;}
        return s->place?cb_fmt(b,"%sに、%sと%sがいた。",s->place,a,z):cb_fmt(b,"%sと%sは、ふと足を止めた。",a,z);
    }
    if(action==1){
        switch(s->kind){
        case SC_FIRST:return cb_fmt(b,en?"\n\n\"I've always wondered what %s really looks like,\" the first said.":"\n\n「ねえ、%sって、どんなものなの？」",t);
        case SC_DISAGREE:return cb_fmt(b,en?"\n\n\"I don't think we agree about %s,\" the first said, setting a cup down.":"\n\n「%sについて、私はあなたと同じ考えではない」",t);
        case SC_REUNION:return cb_add(b,en?"\n\n\"I almost didn't recognize you,\" the first said, then laughed.":"\n\n「変わったね。最初、誰だか分からなかった」");
        case SC_COOPERATE:return cb_fmt(b,en?"\n\n\"Let's work on %s together. I'll take the first part,\" the first offered.":"\n\n「%s、一人でやるより、二人で分けたほうがいい。最初は私がやるよ」",t);
        case SC_APOLOGY:return cb_add(b,en?"\n\n\"I should have listened before I spoke,\" the first admitted.":"\n\n「ごめん。あのとき、話を聞いてから言うべきだった」");
        default:return cb_fmt(b,en?"\n\n\"What do you think about %s?\" the first asked.":"\n\n「%sについて、どう思う？」",t);
        }
    }
    if(action==2){
        switch(s->kind){
        case SC_FIRST:return cb_add(b,en?"\n\"Descriptions only get you so far. Come a little closer,\" came the answer.":"\n「言葉だけじゃ伝わらないな。もう少し近くへ行こう」");
        case SC_DISAGREE:return cb_add(b,en?"\n\"Then tell me what you are trying to protect. We might be starting from different assumptions.\"":"\n「じゃあ、何を守りたいのか聞かせてよ。そこが違うのかもしれない」");
        case SC_REUNION:return cb_add(b,en?"\n\"And you still laugh the same way. I've missed that.\"":"\n「でも、笑い方は昔のままだね」");
        case SC_COOPERATE:return cb_add(b,en?"\n\"Good. I'll handle the other part, and we'll check the result together.\"":"\n「分かった。残りは私がやる。終わったら一緒に確認しよう」");
        case SC_APOLOGY:return cb_add(b,en?"\n\"It hurt. I needed you to understand that, not just say the words.\"":"\n「傷ついたんだよ。ただ謝ってほしかったわけじゃない」");
        default:return cb_add(b,en?"\n\"I haven't decided yet. What matters most to you?\"":"\n「まだ決めていないよ。あなたにとって、一番大事なことは何？」");
        }
    }
    if(action==3){
        switch(s->kind){
        case SC_FIRST:
            if(s->sensory&&!cb_fmt(b,"\n%s",s->sensory))return false;
            return cb_add(b,en?" The first paused, taking in what words had not conveyed.":" 思わず立ち止まり、さっきまでの質問を忘れてしまった。");
        case SC_DISAGREE:return cb_add(b,en?"\nThe first started to answer, stopped, and asked a different question. \"What would make your approach fail?\" The argument became a conversation.":"\n言い返しかけて、口をつぐんだ。「じゃあ、どうなったら君の考えでもうまくいかない？」。声の調子が変わった。");
        case SC_REUNION:return cb_add(b,en?"\nThey exchanged the small details of the years apart, filling in the gaps one at a time.":"\n会わなかった年月のことを一つずつ話した。沈黙さえ、いつの間にか昔と同じになっていた。");
        case SC_COOPERATE:return cb_add(b,en?"\nThey divided the work, each leaving room for the other. When they finished their parts, they checked them together.":"\n作業を分け、互いの手元を見ながら進めた。終わったところを二人で確かめると、一人では気づかなかった箇所が見つかった。");
        case SC_APOLOGY:return cb_add(b,en?"\n\"You're right. Next time I'll ask instead of deciding for you.\" The second person waited, then nodded.":"\n「そうだね。次からは勝手に決めず、先に聞くよ」。しばらく間を置いて、相手は小さくうなずいた。");
        default:return cb_add(b,en?"\nThey began with one specific example. The answer mattered less, for a moment, than understanding why their views differed.":"\n具体的な出来事を一つ挙げて、それぞれの考えを話した。結論を急ぐより、違いがどこから来るのかを確かめた。");
        }
    }
    if(action==4){
        switch(s->kind){
        case SC_FIRST:return cb_add(b,en?"\n\n\"Now I understand why you couldn't explain it,\" the first whispered.":"\n\n「……こういうことだったんだね」。隣から返事はなかった。ただ、同じ景色をしばらく眺めていた。");
        case SC_DISAGREE:return cb_add(b,en?"\n\nThey had not settled the disagreement, but they knew exactly where it lay. Neither needed to raise a voice.":"\n\n意見はすぐには一致しなかった。それでも、どこが違うのかは分かった。もう声を荒げる必要はなかった。");
        case SC_REUNION:return cb_add(b,en?"\n\nBefore leaving, they agreed not to wait so long next time.":"\n\n別れ際、今度はこんなに長く待たないで会おうと約束した。");
        case SC_COOPERATE:return cb_add(b,en?"\n\nThey made the last adjustment together and stepped back to look at their work.":"\n\n最後の調整を二人で終え、少し下がって出来上がったものを眺めた。");
        case SC_APOLOGY:return cb_add(b,en?"\n\nThe apology had not erased the past, but it gave them a way to move forward.":"\n\n過去が消えたわけではない。それでも、次にどう向き合うかは二人の間で決まった。");
        default:return cb_add(b,en?"\n\nThey left the question open, but each now understood the other's reason for asking it.":"\n\n答えはまだ出ていなかった。けれど、なぜその問いを持ったのかは、互いに少し分かるようになっていた。");
        }
    }
    return false;
}
bool scene_text(const Knowledge *k,const char *input,bool *handled,bool *unsupported,Evidence *e){
    *handled=false;*unsupported=false;Scene s={0};s.en=chat_is_english(input);
    if(!parse(&s,input)){release(&s);return true;}
    *handled=true;
    if(s.kind==SC_FIRST){
        const char *topic=kb_alias(k,"entity",s.topic);
        const char *description=kb_alias(k,s.en?"scene-en":"scene-ja",topic);
        if(!chat_equal(description,topic))s.sensory=description;
    }
    const char *const constraints[]={"exactly ","at least ","less than ","must include","must contain","without ","以内","以上","以下","文字","語で","必ず","禁止","含めて"};
    if(any(input,constraints,sizeof(constraints)/sizeof(*constraints))){*unsupported=true;release(&s);return true;}
    const MdPlanAction domain[]={{0,0,ST_SET,0,0},{ST_SET,0,ST_OPEN,0,1},{ST_OPEN,0,ST_RESPONSE,0,2},{ST_RESPONSE,0,ST_SHIFT,0,3},{ST_SHIFT,0,ST_CLOSE,0,4}};
    MdPlanPath path={0};bool ok=plan_solve(0,ST_CLOSE,0,domain,5,&path);ChatBuf b={0},doc={0};
    if(ok&&path.found){
        for(size_t i=0;i<path.count&&ok;i++)ok=turn(&b,&s,path.actions[i]);
        if(ok)ok=cb_fmt(&doc,"%s\nFiction: participant A=%s; participant B=%s; requested scene=%s; topic=%s; state transitions=",input,s.a,s.b,s.event,s.topic);
        for(size_t i=0;i<path.count&&ok;i++)ok=cb_fmt(&doc," %llu->%llu",(unsigned long long)path.states[i],(unsigned long long)path.states[i+1]);
        if(ok)ok=evidence_add(e,b.s,"創作・登場人物間の場面遷移",doc.s,"scene-planner-v1");
    }else if(ok)*unsupported=true;
    free(b.s);free(doc.s);release(&s);return ok;
}
