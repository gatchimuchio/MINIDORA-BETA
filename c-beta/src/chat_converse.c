/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Language operators bind arbitrary propositions, not pre-enumerated topic
 * answers. The user utterance stays attached to each transformation. */
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
/* Do not interpret a discourse marker inside a quotation as the
   speaker's own connective. Apostrophes inside English words remain text. */
static const char *loc(const char *s,const char *q){
    const char *stack[16];size_t n=0;
    for(;*s;s++){
        if(n&&at(s,stack[n-1])){s+=strlen(stack[--n])-1;continue;}
        const char *close=at(s,"「")?"」":at(s,"『")?"』":at(s,"“")?"”":*s=='"'?"\"":NULL;
        if(close){if(n==16)return NULL;stack[n++]=close;s+=(*s=='"'?1:3)-1;continue;}
        if(!n&&at(s,q))return s;
    }
    return NULL;
}
static bool end(const char *s,const char *q){size_t a=strlen(s),b=strlen(q);return a>=b&&at(s+a-b,q);}
static bool cut(char *s,const char *q){if(!end(s,q))return false;s[strlen(s)-strlen(q)]=0;return true;}
static void trim(char *s){char *t=chat_trim(s);if(t){memmove(s,t,strlen(t)+1);free(t);}}
static void clean(char *s){
    const char *marks[]={"。","？","！","?",".","!","、",","};
    trim(s);bool changed=true;
    while(changed){changed=false;for(size_t i=0;i<sizeof(marks)/sizeof(*marks);i++)if(cut(s,marks[i])){trim(s);changed=true;break;}}
}
static bool any(const char *s,const char *const *words,size_t n){for(size_t i=0;i<n;i++)if(chat_contains(s,words[i]))return true;return false;}
static bool exact(const char *s,const char *const *words,size_t n){for(size_t i=0;i<n;i++)if(chat_equal(s,words[i]))return true;return false;}
static char *span(const char *a,const char *z){char *s=chat_slice(a,z?(size_t)(z-a):strlen(a));if(s)clean(s);return s;}
static void frame_free(ConvFrame *f){free(f->subject);free(f->left);free(f->right);free(f->document);*f=(ConvFrame){0};}
void conv_free(ConvPlan *p){for(size_t i=0;i<p->count;i++)frame_free(&p->frames[i]);*p=(ConvPlan){0};}
void conv_context_free(ConvContext *c){frame_free(&c->focus);c->valid=false;c->disputed=false;}
static bool frame_copy(ConvFrame *dst,const ConvFrame *src){
    *dst=(ConvFrame){0};dst->relation=src->relation;dst->english=src->english;dst->negative=src->negative;
    dst->subject=chat_dup(src->subject);dst->left=chat_dup(src->left);dst->right=chat_dup(src->right);dst->document=chat_dup(src->document);
    if((src->subject&&!dst->subject)||(src->left&&!dst->left)||(src->right&&!dst->right)||(src->document&&!dst->document)){frame_free(dst);return false;}
    return true;
}
bool conv_context_set(ConvContext *c,const ConvPlan *p){
    if(p->contextual){if(p->act==CV_CORRECT)c->disputed=true;return true;}
    if(!p->count)return true;
    ConvFrame f={0};if(!frame_copy(&f,&p->frames[p->count-1]))return false;
    conv_context_free(c);c->focus=f;c->valid=true;return true;
}
const char *conv_relation_name(ConvRelation r){
    static const char *const names[]={"叙述","立場","理由関係","対比","条件","目的手段","優先順位","区別","嗜好","意図","話題","感情・経験","条件適用","条件連結","理由連結","範囲限定"};
    return (unsigned)r<sizeof(names)/sizeof(*names)?names[r]:"不明";
}
const char *conv_act_name(ConvAct a){
    static const char *const names[]={"応答","評価","理解確認","訂正","同意確認","継続","理由の検討","範囲の限定"};
    return (unsigned)a<sizeof(names)/sizeof(*names)?names[a]:"不明";
}
static bool set_pair(ConvFrame *f,ConvRelation r,char *a,char *b){
    if(!a||!b||!*a||!*b){free(a);free(b);return false;}
    f->relation=r;f->left=a;f->right=b;return true;
}
static bool pair_at(ConvFrame *f,const char *s,const char *op,ConvRelation r,bool reverse){
    const char *p=loc(s,op);if(!p||p==s||!p[strlen(op)])return false;
    char *a=span(s,p),*b=span(p+strlen(op),NULL);
    if(b){while(at(b,"、")||at(b,",")){size_t n=at(b,"、")?3:1;memmove(b,b+n,strlen(b+n)+1);trim(b);}}
    return reverse?set_pair(f,r,b,a):set_pair(f,r,a,b);
}
static void nominal(char *s){
    const char *ends[]={"ということだ","ということです","であると思う","だと思う","だと思います","である","です","だ","だよ","だね"};
    for(size_t i=0;i<sizeof(ends)/sizeof(*ends);i++)if(cut(s,ends[i]))break;
    trim(s);
}
static const char *skip_person(const char *s){
    const char *const heads[]={"私は","僕は","俺は","わたしは","個人的には","自分は"};
    for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(s,heads[i]))return s+strlen(heads[i]);
    return s;
}
/* Select an explicit topic when a copular contrast binds it. Do not strip
 * particles out of arbitrary proper nouns in an unparsed statement. */
static bool distinction_ja(ConvFrame *f,const char *s){
    const char *op=loc(s,"ではなく"),*wa=NULL;char *a=NULL,*b=NULL,*topic=NULL;
    if(op){wa=loc(s,"は");if(wa&&wa<op&&wa>s){topic=span(s,wa);a=span(wa+3,op);}else a=span(s,op);b=span(op+strlen("ではなく"),NULL);}
    else if((op=loc(s,"であって"))&&(end(s,"ではない")||end(s,"ではありません"))){
        wa=loc(s,"は");if(wa&&wa<op&&wa>s){topic=span(s,wa);b=span(wa+3,op);}else b=span(s,op);
        a=span(op+strlen("であって"),NULL);if(a){cut(a,"ではない");cut(a,"ではありません");}
    }else if((op=loc(s,"と"))&&(end(s,"は別")||end(s,"は別だ")||end(s,"は別です")||end(s,"は違う")||end(s,"は同じではない"))){
        const char *p=loc(op+3,"は");if(p){a=span(s,op);b=span(op+3,p);f->negative=true;}
    }
    if(a){while(at(a,"、"))memmove(a,a+3,strlen(a+3)+1);nominal(a);}
    if(b){while(at(b,"、"))memmove(b,b+3,strlen(b+3)+1);nominal(b);}
    if(!set_pair(f,CV_DISTINCTION,a,b)){free(topic);return false;}f->subject=topic;return true;
}
static bool priority_ja(ConvFrame *f,const char *s){
    const char *p=loc(s,"より");if(!p||p==s)return false;
    const char *ops[]={"が重要","が大事","が必要","を優先","を重視","の方が重要","の方が大事","のほうが大事","のほうが重要"};
    for(size_t i=0;i<sizeof(ops)/sizeof(*ops);i++){
        const char *q=loc(p+strlen("より"),ops[i]);if(!q)continue;
        /* Negative/reported-question priorities are not affirmative choices. */
        if(chat_contains(q,"ない")||chat_contains(q,"ではない")||chat_contains(q,"かどうか"))return false;
        char *a=span(skip_person(s),p),*b=span(p+strlen("より"),q);
        return set_pair(f,CV_PRIORITY,a,b);
    }return false;
}
static bool distinction_en(ConvFrame *f,const char *s){
    const char *not=loc(s," is not "),*but=not?loc(not+8," but "):NULL;
    if(!but||at(not+8,"only ")||at(not+8,"just "))return false;
    char *topic=span(s,not),*a=span(not+8,but),*b=span(but+5,NULL);
    if(!set_pair(f,CV_DISTINCTION,a,b)){free(topic);return false;}
    f->subject=topic;return true;
}
static bool priority_en(ConvFrame *f,const char *s){
    const char *prefer=loc(s,"prefer "),*to=prefer?loc(prefer+7," to "):NULL;
    if(to&&!chat_contains(s,"don't prefer")&&!chat_contains(s,"do not prefer"))return set_pair(f,CV_PRIORITY,span(to+4,NULL),span(prefer+7,to));
    const char *ops[]={" is more important than "," matters more than "," is preferable to "," should come before "};
    for(size_t i=0;i<sizeof(ops)/sizeof(*ops);i++){const char *p=loc(s,ops[i]);if(p)return set_pair(f,CV_PRIORITY,span(p+strlen(ops[i]),NULL),span(s,p));}
    return false;
}
static bool act_phrase(const char *s,ConvAct *a){
    const char *eval[]={"どう思う","どう思いますか","どう思うの","どう考える","どう考えますか","君はどう思う","what do you think","what's your take","what is your take","your thoughts"};
    const char *under[]={"意味わかる","意味分かる","意味がわかる","言ってる意味わかる","言っている意味わかる","わかる","分かる","理解できる","伝わる","do you understand","do you see what i mean","does that make sense"};
    const char *correct[]={"違う","違います","そうじゃない","そうではない","そこじゃない","いや違う","no","that's not what i meant","that is not what i meant","not quite"};
    const char *agree[]={"そう","そうそう","その通り","そのとおり","なるほど","うん","確かに","わかった","わかりました","right","exactly","i see","yes","agreed","okay","ok"};
    const char *cont[]={"続けて","もっと聞かせて","もう少し","それで","続きは","go on","continue","tell me more","and then"};
    const char *why[]={"なぜ","なんで","どうして","それはなぜ","why","how so","why is that"};
    const char *limit[]={"それだけ","それだけでいい","それでいい","それだけでいいと言ってる","それだけでいいと言っている","that is all","that's all","only that","just that"};
    if(exact(s,eval,sizeof(eval)/sizeof(*eval)))*a=CV_EVALUATE;
    else if(exact(s,under,sizeof(under)/sizeof(*under)))*a=CV_UNDERSTAND;
    else if(exact(s,correct,sizeof(correct)/sizeof(*correct)))*a=CV_CORRECT;
    else if(exact(s,agree,sizeof(agree)/sizeof(*agree)))*a=CV_AGREE;
    else if(exact(s,cont,sizeof(cont)/sizeof(*cont)))*a=CV_CONTINUE;
    else if(exact(s,why,sizeof(why)/sizeof(*why)))*a=CV_ASK_REASON;
    else if(exact(s,limit,sizeof(limit)/sizeof(*limit)))*a=CV_LIMIT;
    else return false;
    return true;
}
static bool question(const char *raw,const char *s,bool en){
    if(end(raw,"?")||end(raw,"？"))return true;
    if(en){
        const char *heads[]={"what ","who ","which ","where ","when ","why ","how ","is ","are ","can ","could ","would ","should ","does ","do ","did ","will ","please ","tell ","write ","create ","generate ","explain ","describe ","compare ","list ","give ","calculate ","define ","summarize "};
        for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(s,heads[i]))return true;
    }else{
        const char *const marks[]={"ですか","ますか","でしょうか","なのか","だろうか","とは何","は何","って何","教えて","答えて","説明して","書いて","作って","生成して","検索して","比較して","要約して","計算して","どうすれば","どうしたら","何をすれば"};
        if(any(s,marks,sizeof(marks)/sizeof(*marks)))return true;
        const char *const wh[]={"なぜ","どうして","なんで","どこ","いつ","誰","何故"};
        for(size_t i=0;i<sizeof(wh)/sizeof(*wh);i++)if(at(s,wh[i]))return true;
    }
    return false;
}
static bool known_bare(const Knowledge *k,const char *s){
    const char *canonical=kb_alias(k,"entity",s);
    for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].subject,canonical))return true;
    return false;
}
static bool plain(const char *s,bool en){
    if(en){
        const char *heads[]={"i ","i'm ","i've ","my ","we ","we're ","our ","they ","he ","she ","it ","this ","that "};
        for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(s,heads[i]))return true;
        const char *verbs[]={" is "," are "," was "," were "," has "," have "," became "," seems "," feels "," went "," said "," made "," worked "," failed "," happened "};
        return any(s,verbs,sizeof(verbs)/sizeof(*verbs));
    }
    const char *tails[]={"です","ます","だ","である","した","する","している","してる","だった","ない","たい","かった","ました","んだ","よね","だよ","ですね","なあ","かな","だな","と思う","と思います","ってる","だろう","かもしれない","れた","いた","えた","んだ","った","嬉しい","楽しい","悲しい","寂しい","つらい","辛い","困った","痛い","眠い"};
    for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++)if(end(s,tails[i]))return true;
    return chat_contains(s,"、")||chat_contains(s,"は")||chat_contains(s,"が")||chat_contains(s,"を");
}
static bool reason_ja(ConvFrame *f,const char *s){
    const char *p=loc(s,"から");if(!p||p==s)return false;
    char *head=span(s,p);if(!head)return false;
    const char *const endings[]={"い","た","る","だ","ない","です","ます","かった","ている"};
    bool predicate=false;for(size_t i=0;i<sizeof(endings)/sizeof(*endings);i++)if(end(head,endings[i]))predicate=true;
    free(head);return predicate&&pair_at(f,s,"から",CV_REASON,false);
}
static bool frame_build(const Knowledge *k,const char *s,const char *raw,bool en,ConvFrame *f){
    f->english=en;f->document=chat_dup(raw);if(!f->document)return false;
    const char *p=s;bool pair=false;
    if(en){
        if(distinction_en(f,s)||priority_en(f,s))pair=true;
        else if(pair_at(f,s," rather than ",CV_DISTINCTION,true))pair=true;
        else if(pair_at(f,s," because ",CV_REASON,true))pair=true;
        else if(pair_at(f,s," so that ",CV_PURPOSE,true))pair=true;
        else if(at(s,"if ")&&pair_at(f,s+3,",",CV_CONDITION,false))pair=true;
        else if(pair_at(f,s," but ",CV_CONTRAST,false)||pair_at(f,s," however ",CV_CONTRAST,false)||pair_at(f,s," therefore ",CV_REASON,false)||pair_at(f,s," so ",CV_REASON,false))pair=true;
        if(!pair){
            const char *scope[]={"i only need ","all i want is ","all we need is ","i only want "};
            for(size_t i=0;i<sizeof(scope)/sizeof(*scope);i++)if(at(s,scope[i])){f->relation=CV_SCOPE;p=s+strlen(scope[i]);break;}
            const char *pref[]={"i like ","i love ","i enjoy ","i dislike ","i hate ","i don't like "};
            for(size_t i=0;i<sizeof(pref)/sizeof(*pref);i++)if(p==s&&at(s,pref[i])){f->relation=CV_PREFERENCE;f->negative=i>=3;p=s+strlen(pref[i]);break;}
            if(p==s){
                const char *goals[]={"i want to ","i hope to ","i plan to ","i'm trying to ","we want to "};
                for(size_t i=0;i<sizeof(goals)/sizeof(*goals);i++)if(at(s,goals[i])){f->relation=CV_INTENTION;p=s+strlen(goals[i]);break;}
                const char *opinions[]={"i think ","i believe ","in my opinion ","i feel that "};
                if(p==s)for(size_t i=0;i<sizeof(opinions)/sizeof(*opinions);i++)if(at(s,opinions[i])){f->relation=CV_ATTITUDE;p=s+strlen(opinions[i]);break;}
            }
        }
    }else{
        if(distinction_ja(f,s)||priority_ja(f,s))pair=true;
        else{
            const char *condition=at(s,"もし")?s+strlen("もし"):s;
            if(pair_at(f,condition,"なら、",CV_CONDITION,false)||pair_at(f,condition,"ならば、",CV_CONDITION,false)||pair_at(f,condition,"場合、",CV_CONDITION,false)||pair_at(f,condition,"ならば",CV_CONDITION,false)||pair_at(f,condition,"なら",CV_CONDITION,false))pair=true;
            else if(pair_at(f,s,"ために、",CV_PURPOSE,false)||pair_at(f,s,"のために",CV_PURPOSE,false))pair=true;
            else if(pair_at(f,s,"ので、",CV_REASON,false)||pair_at(f,s,"から、",CV_REASON,false)||pair_at(f,s,"だから、",CV_REASON,false)||pair_at(f,s,"が理由で",CV_REASON,false)||pair_at(f,s,"ので",CV_REASON,false)||reason_ja(f,s))pair=true;
            else if(pair_at(f,s,"けれども",CV_CONTRAST,false)||pair_at(f,s,"けれど",CV_CONTRAST,false)||pair_at(f,s,"けど",CV_CONTRAST,false)||pair_at(f,s,"しかし、",CV_CONTRAST,false)||pair_at(f,s,"一方で、",CV_CONTRAST,false)||pair_at(f,s,"なのに",CV_CONTRAST,false))pair=true;
        }
        if(!pair){
            const char *q=skip_person(s);
            const char *scope[]={"だけでいい","だけで十分","だけが必要だ","だけが必要","だけを求めている","だけを求めてる"};
            for(size_t i=0;i<sizeof(scope)/sizeof(*scope);i++)if(end(q,scope[i])&&strlen(q)>strlen(scope[i])){
                f->left=span(q,q+strlen(q)-strlen(scope[i]));f->relation=CV_SCOPE;break;
            }
            const char *const prefs[]={"が好き","が大好き","が苦手","が嫌い","は好き","は苦手","は嫌い"};
            for(size_t i=0;i<sizeof(prefs)/sizeof(*prefs);i++){
                const char *z=loc(q,prefs[i]);if(!f->left&&z&&z>q&&!chat_contains(z,"ではない")&&!chat_contains(z,"じゃない")){
                    const char *wa=loc(q,"は");
                    if(wa&&wa<z&&wa>q){f->subject=span(q,wa);f->left=span(wa+3,z);}
                    else f->left=span(q,z);
                    f->negative=i==2||i==3||i>=5;f->relation=CV_PREFERENCE;break;
                }
            }
            if(!f->left){
                const char *goals[]={"したい","したいんだ","したいです","たいと思う","たいな","たいけど","たい"};
                for(size_t i=0;i<sizeof(goals)/sizeof(*goals);i++)if(end(q,goals[i])){f->relation=CV_INTENTION;p=q;break;}
                const char *opinions[]={"と思う","と思います","と考える","と考えている","と思っている","と思ってる","と思うんだ"};
                if(f->relation==CV_REPORT)for(size_t i=0;i<sizeof(opinions)/sizeof(*opinions);i++)if(end(s,opinions[i])){
                    f->left=span(s,s+strlen(s)-strlen(opinions[i]));if(f->left)nominal(f->left);f->relation=CV_ATTITUDE;break;
                }
            }
        }
    }
    if(!pair&&!f->left&&f->relation==CV_REPORT){
        const char *const enfeel[]={"i'm tired","i am tired","i feel tired","i'm exhausted","i am exhausted","i feel happy","i'm happy","i am happy","i'm sad","i am sad","i feel sad","i'm worried","i am worried","i feel anxious","i'm relieved","i am relieved"};
        const char *const jafeel[]={"疲れた","疲れている","疲れてる","嬉しい","楽しい","悲しい","寂しい","つらい","辛い","しんどい","不安だ","ほっとした","イライラする","落ち込んでいる"};
        if(en){for(size_t i=0;i<sizeof(enfeel)/sizeof(*enfeel);i++)if(at(s,enfeel[i])){f->relation=CV_FEELING;f->negative=i<5||(i>=8&&i<=13);break;}}
        else for(size_t i=0;i<sizeof(jafeel)/sizeof(*jafeel);i++)if(end(s,jafeel[i])&&!loc(skip_person(s),"は")&&!loc(skip_person(s),"が")){
            f->relation=CV_FEELING;f->negative=i<3||(i>=5&&i<=10)||i>=12;break;
        }
    }
    if(!pair&&!f->left){f->left=chat_dup(p);if(f->relation==CV_REPORT&&!plain(s,en)&&!known_bare(k,s))f->relation=CV_TOPIC;}
    if(!f->left||!*f->left){frame_free(f);return false;}
    return true;
}
static bool append_connected(ConvPlan *p,const char *s,const char *raw){
    if(!p->count)return false;
    const char *const causes[]={"なぜなら","because "},*const results[]={"だから","従って","したがって","therefore ","so "},*const conflicts[]={"しかし","でも","ただし","but ","however "};
    const char *tail=NULL;ConvRelation rel=CV_REASON;bool reverse=false;
    for(size_t i=0;i<sizeof(causes)/sizeof(*causes);i++)if(at(s,causes[i])){tail=s+strlen(causes[i]);reverse=true;break;}
    if(!tail)for(size_t i=0;i<sizeof(results)/sizeof(*results);i++)if(at(s,results[i])){tail=s+strlen(results[i]);break;}
    if(!tail)for(size_t i=0;i<sizeof(conflicts)/sizeof(*conflicts);i++)if(at(s,conflicts[i])){tail=s+strlen(conflicts[i]);rel=CV_CONTRAST;break;}
    if(!tail)return false;
    while(at(tail,"、")||*tail==','||*tail==' ')tail+=at(tail,"、")?3:1;
    if(!*tail)return false;
    ConvFrame *prev=&p->frames[p->count-1];
    if(strlen(prev->document)+strlen(raw)+1>CHAT_TEXT_MAX)return false;
    /* A compound predecessor is kept whole. Selecting an isolated operand
       would lose a condition or reverse a comparison. */
    char *a=span(prev->right?prev->document:prev->left,NULL),*b=span(tail,NULL);if(!a||!b||!*a||!*b){free(a);free(b);return false;}
    ChatBuf doc={0};cb_fmt(&doc,"%s\n%s",prev->document,raw);char *d=cb_take(&doc);if(!d){free(a);free(b);return false;}
    free(prev->left);free(prev->right);free(prev->subject);free(prev->document);prev->subject=NULL;prev->negative=false;prev->left=reverse?b:a;prev->right=reverse?a:b;prev->document=d;prev->relation=rel;return true;
}
/* Compose only explicitly matching operands. A causal chain records the
 * speaker's link sequence; it does not assert a direct cause. A conditional
 * chain is a derived implication within the user's supplied premises. */
static bool condition_relation(ConvRelation r){return r==CV_CONDITION||r==CV_CONDITION_CHAIN;}
static bool derive_frame(const ConvFrame *a,const ConvFrame *b,ConvFrame *out,bool *made){
    *made=false;
    if(a->english!=b->english||strlen(a->document)+strlen(b->document)+1>CHAT_TEXT_MAX)return true;
    ConvRelation r;const char *left=NULL,*right=NULL,*middle=NULL;
    if(condition_relation(a->relation)&&b->relation==CV_REPORT&&chat_equal(a->left,b->left)){
        r=CV_CONDITION_APPLIED;left=a->left;right=a->right;
    }else if(condition_relation(a->relation)&&condition_relation(b->relation)&&chat_equal(a->right,b->left)){
        r=CV_CONDITION_CHAIN;left=a->left;middle=a->right;right=b->right;
    }else if((a->relation==CV_REASON||a->relation==CV_REASON_CHAIN)&&b->relation==CV_REASON&&chat_equal(a->right,b->left)){
        r=CV_REASON_CHAIN;left=a->left;middle=a->right;right=b->right;
    }else return true;
    ChatBuf doc={0};cb_fmt(&doc,"%s\n%s",a->document,b->document);
    *out=(ConvFrame){0};out->relation=r;out->english=a->english;
    out->left=chat_dup(left);out->right=chat_dup(right);out->subject=chat_dup(middle);out->document=cb_take(&doc);
    if(!out->left||!out->right||(middle&&!out->subject)||!out->document){frame_free(out);return false;}
    *made=true;return true;
}
bool conv_parse(const Knowledge *k,const char *input,const ConvContext *prior,ConvPlan *p){
    *p=(ConvPlan){0};p->english=chat_is_english(input);p->act=CV_RESPOND;
    /* Structured payloads, logical premises, explicit commands and factual
       interrogatives retain their established modules and scope. */
    if(chat_contains(input,"前提:")||chat_contains(input,"資料:")||chat_contains(input,"Premises:")||chat_contains(input,"Passage:")||strchr(input,'\t'))return true;
    char *parts[CONV_MAX]={0};size_t n=lang_sentences(input,parts,CONV_MAX);if(!n)return true;
    bool ok=true,eligible=true;
    for(size_t i=0;i<n&&ok&&eligible;i++){
        char *s=chat_dup(parts[i]);if(!s){ok=false;break;}clean(s);
        ConvAct act=CV_RESPOND;
        if(act_phrase(s,&act)){p->act=act;free(s);continue;}
        const char *const corrections[]={"違う、","違います、","そうではなく、","そうじゃなくて、","no, ","not quite, "};
        for(size_t j=0;j<sizeof(corrections)/sizeof(*corrections);j++)if(at(s,corrections[j])){
            p->act=CV_CORRECT;memmove(s,s+strlen(corrections[j]),strlen(s+strlen(corrections[j]))+1);clean(s);break;
        }
        /* An opinion question can follow any open-vocabulary proposition. */
        bool suffix_meta=false;
        const char *const suffixes[]={"どう思う","どう思いますか","どう考える","意味わかる","意味分かる",", what do you think",", do you understand"};
        for(size_t j=0;j<sizeof(suffixes)/sizeof(*suffixes);j++)if(end(s,suffixes[j])&&strlen(s)>strlen(suffixes[j])){
            suffix_meta=true;
            p->act=j==3||j==4||j==6?CV_UNDERSTAND:CV_EVALUATE;cut(s,suffixes[j]);clean(s);
            cut(s,"について");cut(s,"けど");cut(s,"けれど");clean(s);break;
        }
        if(!*s){free(s);continue;}
        if(!suffix_meta&&question(parts[i],s,p->english)){eligible=false;free(s);break;}
        if(p->act==CV_RESPOND&&known_bare(k,s)){eligible=false;free(s);break;}
        bool connected=false;
        if(!p->count&&prior&&prior->valid&&!prior->disputed&&prior->focus.english==p->english){
            /* Only explicitly connective clauses can refer to the preceding
               turn this way; a fresh topic never inherits its predecessor. */
            if(at(s,"だから")||at(s,"なぜなら")||at(s,"従って")||at(s,"したがって")||at(s,"しかし")||at(s,"でも")||at(s,"ただし")||at(s,"because ")||at(s,"therefore ")||at(s,"so ")||at(s,"but ")||at(s,"however ")){
                ok=frame_copy(&p->frames[0],&prior->focus);
                if(ok){p->count=1;connected=append_connected(p,s,parts[i]);if(!connected){frame_free(&p->frames[0]);p->count=0;}}
                else{free(s);break;}
            }
        }
        if(!connected&&!append_connected(p,s,parts[i])){
            if(p->count==CONV_MAX){eligible=false;free(s);break;}
            ok=frame_build(k,s,parts[i],p->english,&p->frames[p->count]);if(ok)p->count++;else frame_free(&p->frames[p->count]);
        }
        free(s);
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    if(!ok||!eligible){conv_free(p);return ok;}
    if(!p->count&&p->act!=CV_RESPOND){
        p->handled=true;p->contextual=true;
        if(prior&&prior->valid&&!prior->disputed){ok=frame_copy(&p->frames[0],&prior->focus);if(ok)p->count=1;}else p->ambiguous=p->act!=CV_AGREE;
    }else if(p->count){
        p->handled=true;
        /* Keep the spoken premises in the plan; append a separately judged
           interpretation of any exact matching chain. */
        size_t observed=p->count;
        const ConvFrame *previous=prior&&prior->valid&&!prior->disputed?&prior->focus:NULL;
        for(size_t i=0;i<observed&&ok&&p->count<CONV_MAX;i++){
            if(previous){
                bool made=false;ok=derive_frame(previous,&p->frames[i],&p->frames[p->count],&made);
                if(made){previous=&p->frames[p->count++];continue;}
            }
            previous=&p->frames[i];
        }
    }
    if(!ok)conv_free(p);
    return ok;
}
/* Surface realization is a composition of the observed relation and the
 * conversational act. No retrieved/user proposition becomes a world fact
 * merely because it appears in a fluent response. */
static bool render_relation(ChatBuf *b,const ConvFrame *f,ConvAct act,bool en){
    const char *a=f->left,*z=f->right,*s=f->subject;
    bool evaluate=act==CV_EVALUATE||act==CV_ASK_REASON||act==CV_CONTINUE;
    switch(f->relation){
    case CV_REASON:
        if(act==CV_ASK_REASON){
            if(en)cb_fmt(b,"The reason stated earlier for \"%s\" was \"%s\". That is the reason given in the conversation; it does not establish the actual cause independently.",z,a);
            else cb_fmt(b,"先ほどの話では「%s」の理由は「%s」です。これが会話中で示された理由であり、実際の因果関係が確認されたこととは別です。",z,a);
            break;
        }
        if(en){cb_fmt(b,"The link you are making is from \"%s\" to \"%s\". ",a,z);cb_add(b,evaluate?"To establish that explanation, check whether the result would still occur without the proposed cause.":"That makes the first point a proposed explanation of the second, rather than a separate observation.");}
        else{cb_fmt(b,"「%s」を理由として「%s」という話ですね。",a,z);cb_add(b,evaluate?"結果が生じたことと、その理由が成立することは別です。その理由がなければ結果も変わるのかを考えると、因果関係を確かめられます。":"前者を後者の理由として位置づけているわけです。結果そのものと、その理由は分けて考えられます。");}
        break;
    case CV_CONTRAST:
        if(en)cb_fmt(b,"There are two sides here: \"%s\", but also \"%s\". Taking the first point alone would leave the second out. The question is how they relate, rather than which one to ignore.",a,z);
        else cb_fmt(b,"「%s」という側面がある一方で、「%s」という側面もあるのですね。前者だけでは後者を扱いきれないので、両者が成り立つ条件を分けて考えるのがよさそうです。",a,z);
        break;
    case CV_CONDITION:
        if(en)cb_fmt(b,"If %s, then %s is the proposed consequence. That conclusion depends on the condition; it need not follow when the condition is absent.",a,z);
        else cb_fmt(b,"「%s」という条件のもとで、「%s」となるという整理ですね。この結論はあくまでその条件つきであり、条件が変わった場合まで同じ結論にはできません。",a,z);
        break;
    case CV_PURPOSE:
        if(en)cb_fmt(b,"You are connecting the goal \"%s\" with the means \"%s\". The means should be judged by whether it actually advances the goal, not treated as an end in itself.",a,z);
        else cb_fmt(b,"目的は「%s」で、手段は「%s」という関係ですね。その手段が目的に適合するかが判断基準であって、手段自体を目的にする必要はありません。",a,z);
        break;
    case CV_PRIORITY:
        if(en)cb_fmt(b,"You would put %s ahead of %s. If a choice forces a trade-off, the priority you stated means preserving %s first; it does not necessarily require abandoning %s.",z,a,z,a);
        else cb_fmt(b,"%sよりも%sを優先する、ということですね。両立できない場面なら、まず%sを満たす選択を検討することになります。%sまで否定する必要はありません。",a,z,z,a);
        break;
    case CV_DISTINCTION:
        if(en){if(f->negative)cb_fmt(b,"You are distinguishing %s from %s. ",a,z);else cb_fmt(b,"The distinction is between %s and %s%s%s. ",a,z,s?" in the context of ":"",s?s:"");cb_add(b,"Conclusions that depend on one meaning cannot automatically be carried over to the other.");}
        else if(f->negative)cb_fmt(b,"%sと%sを同一視しない、という区別ですね。一方について成立する判断が、そのまま他方にも成立するとは限りません。",a,z);
        else{if(s&&*s)cb_fmt(b,"%sについて、",s);cb_fmt(b,"%sではなく%sとして捉える、という区別ですね。%sを前提にした判断を、そのまま%sに適用することはできません。",a,z,a,z);}
        break;
    case CV_PREFERENCE:
        if(s){cb_fmt(b,"%sは%sが%sという話ですね。本人が何を好むかと、それが一般的にどう評価されるかは別です。",s,a,f->negative?"好みでない、または苦手":"好き");break;}
        if(en)cb_fmt(b,f->negative?"%s isn't something you enjoy. What part of it puts you off?":"You enjoy %s. What do you like most about it?",a);
        else cb_fmt(b,f->negative?"%sがあまり得意ではない、あるいは好みではないのですね。特にどんなところが気になりますか？":"%sがお好きなんですね。特にどんなところが気に入っていますか？",a);
        break;
    case CV_INTENTION:
        if(en)cb_fmt(b,"Your aim is to %s. What would count as achieving it? If that is clear, the next step can be chosen around it rather than the other way round.",a);
        else cb_fmt(b,"「%s」という希望があるのですね。どういう状態になれば達成できたと言えるのかが定まると、そこから必要な手段を考えられます。",a);
        break;
    case CV_ATTITUDE:
        if(en)cb_fmt(b,evaluate?"Your position is that \"%s\". I would examine what assumptions support that conclusion, and whether a counterexample changes it.":"You are putting forward the view that \"%s\". The important part is the reasoning behind that view, not simply whether someone agrees with it.",a);
        else cb_fmt(b,evaluate?"「%s」という立場ですね。その判断の前提が何か、前提が変わっても同じ結論になるかを検討すると、主張の適用範囲が見えてきます。":"「%s」という見方なのですね。単に賛否を決めるより、その見方が成り立つ条件を考えると意味がはっきりします。",a);
        break;
    case CV_REPORT:
        if(en){
            if(act==CV_UNDERSTAND||act==CV_CORRECT)cb_fmt(b,"I take the point to be: \"%s\". I will keep that statement separate from any additional assumption.",a);
            else if(evaluate)cb_fmt(b,"On your statement \"%s\", the next step is to distinguish what is observed from the explanation for it. What led to that conclusion?",a);
            else cb_fmt(b,"You mentioned \"%s\". What part of that stands out to you?",a);
        }else{
            if(act==CV_UNDERSTAND||act==CV_CORRECT)cb_fmt(b,"要点は「%s」ということですね。そこに別の要求や解釈を付け足さないようにします。",a);
            else if(evaluate)cb_fmt(b,"「%s」という点について、起きたことと、その理由・評価は分けて考えられます。どの部分を一番問題にしていますか？",a);
            else cb_fmt(b,"「%s」ということなんですね。そこからどんなことを感じたのか、もう少し聞いてみたいです。",a);
        }
        break;
    case CV_SCOPE:
        if(en)cb_fmt(b,"The requirement is only %s. Other capabilities are not additional requirements unless they are necessary for that purpose.",a);
        else cb_fmt(b,"必要なのは「%s」だけですね。それを実現するために必要な手段と、別の機能を追加することは区別します。",a);
        break;
    case CV_CONDITION_APPLIED:
        if(en)cb_fmt(b,"Applying your earlier condition to your new statement, %s is satisfied in the stated situation. Your premise therefore yields %s. This is a conclusion under that premise, not independently verified.",a,z);
        else cb_fmt(b,"今の発言は先ほどの条件「%s」に該当します。その条件文からは「%s」が導かれます。ただし、これは会話内で示された前提に基づく結論です。",a,z);
        break;
    case CV_CONDITION_CHAIN:
        if(en)cb_fmt(b,"Combining the two stated conditions: %s implies %s, and %s implies %s. Thus, under both premises, %s implies %s.",a,s,s,z,a,z);
        else cb_fmt(b,"二つの条件を連結すると、「%s」なら「%s」、そこから「%s」なら「%s」です。両方の前提が成立する範囲では「%s」なら「%s」と導けます。",a,s,s,z,a,z);
        break;
    case CV_REASON_CHAIN:
        if(en)cb_fmt(b,"The explanations connect through %s: %s to %s to %s. That is the chain of reasons given; it does not by itself verify a direct causal link.",s,a,s,z);
        else cb_fmt(b,"理由の連鎖は「%s」から「%s」、そして「%s」です。中間の「%s」を経由する説明として整理できますが、最初と最後の直接的な因果関係を証明したわけではありません。",a,s,z,s);
        break;
    case CV_FEELING:
        if(en)cb_fmt(b,f->negative?"That sounds difficult. You said \"%s\". Do you want to talk about what happened, or would you rather leave it there for now?":"I'm glad to hear that. You said \"%s\". What happened?",a);
        else cb_fmt(b,f->negative?"「%s」と感じているんですね。無理に理由を決めつけずに話を聞きます。何かあったんですか？":"「%s」と感じているんですね。何がそう感じさせたんですか？",a);
        break;
    case CV_TOPIC:
        if(en)cb_fmt(b,"We can talk about %s. Which aspect interests you most?",a);
        else cb_fmt(b,"%sについてですね。どのような話をしてみたいですか？",a);
        break;
    }
    return !b->failed;
}
bool conv_render(ChatBuf *b,const ConvPlan *p,const MdDecisionResult *d){
    bool en=p->english;
    if(!p->count){
        if(p->act==CV_AGREE)return cb_add(b,en?"All right.":"はい。");
        if(p->act==CV_CORRECT)return cb_add(b,en?"I see that my interpretation was wrong. Which part should I correct?":"解釈が違ったのですね。どの部分を訂正すべきか教えてください。");
        return cb_add(b,en?"I need the point you are referring to before I can respond to it.":"何についての話か、対象をもう少し教えてください。");
    }
    if(p->contextual&&p->act==CV_CORRECT)return cb_add(b,en?"Understood: my previous interpretation was not right. I won't guess your intended correction. What should change?":"先ほどの解釈が違ったのですね。訂正内容を勝手に推定せず、どの点が違ったのか確認します。");
    if(p->contextual&&p->act==CV_AGREE)return cb_add(b,en?"Understood. I'll keep that point in mind as we continue.":"了解です。その認識のまま話を続けます。");
    if(p->contextual&&p->act==CV_LIMIT){
        const ConvFrame *f=&p->frames[0];
        if(f->relation==CV_DISTINCTION&&!f->negative){
            if(en)return cb_fmt(b,"Understood. The intended meaning is %s, not %s. I will not add a separate requirement.",f->right,f->left);
            return cb_fmt(b,"了解です。%s%s%sではなく%sという意味に限定します。別の要求は追加しません。",f->subject?f->subject:"",f->subject?"は":"",f->left,f->right);
        }
        if(f->relation==CV_SCOPE)return cb_fmt(b,en?"Understood. Only %s.":"了解です。「%s」だけに限定します。",f->left);
        if(f->relation==CV_PRIORITY){
            if(en)return cb_fmt(b,"Understood. The priority is %s. I will not add a separate requirement.",f->right);
            return cb_fmt(b,"了解です。%sを優先するという範囲に限定します。別の要求は追加しません。",f->right);
        }
        if(en)return cb_fmt(b,"Understood. I will stay within what you specified: \"%s\".",f->document);
        return cb_fmt(b,"了解です。「%s」という発言の範囲に限定して話を続けます。",f->document);
    }
    if(p->act==CV_ASK_REASON&&p->contextual&&p->frames[0].relation!=CV_REASON&&p->frames[0].relation!=CV_REASON_CHAIN&&p->frames[0].relation!=CV_CONDITION_APPLIED){
        return cb_fmt(b,en?"You asked why, but the previous statement (\"%s\") did not specify a reason. Which aspect should we examine?":"「%s」についての理由ですね。先ほどの発言ではその理由が明示されていないので、どの観点から考えるか確認したいです。",p->frames[0].document);
    }
    if(p->act==CV_UNDERSTAND)cb_add(b,en?"Yes. ":"はい。");
    if(p->act==CV_CORRECT)cb_add(b,en?"Understood. ":"訂正を受け取りました。");
    for(size_t i=0;i<p->count;i++){
        if(i)cb_add(b,en?" ":"\n");
        if(i>=d->count||d->items[i].kind!=MD_DECISION_CONFIRMED){cb_add(b,en?"I cannot determine that relation.":"その関係は確定できません。");continue;}
        if(!render_relation(b,&p->frames[i],p->act,en))return false;
    }
    return !b->failed;
}
