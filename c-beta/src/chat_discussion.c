/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool has(const char *v,const char *s){return v&&loc(v,s)!=NULL;}
static bool any(const char *s,const char *const *words,size_t n){for(size_t i=0;i<n;i++)if(has(s,words[i]))return true;return false;}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
static bool active(const MeaningRecord *r,bool en){return !r->withdrawn&&r->english==en;}
static bool document(ChatBuf *b,const char *s){
    if(!s||!*s)return true;
    /* Exact whole-source deduplication, never partial text omission. */
    if(b->s&&same(b->s,s))return true;
    if(b->n)cb_add(b,"\n");
    return cb_add(b,s);
}
enum {DQ_UNDERSTAND=1,DQ_EVALUATE=2,DQ_COUNTER=4,DQ_ADVICE=8,DQ_REPHRASE=16,DQ_ELABORATE=32,DQ_REF=64};
typedef struct {unsigned acts;bool scoped,english,brief,formal;int ref;} DRequest;
static DRequest request(const char *input){
    DRequest q={0};q.english=chat_is_english(input);
    const char *const protected[]={"資料:","資料：","前提:","前提：","仮定:","仮定：","英訳:","和訳:","検索:","覚えて:","忘れて:","Text:","Premises:","Assume:","Search:","Remember:","Translate:","\"","「","『"};
    if(any(input,protected,sizeof(protected)/sizeof(*protected)))return q;
    if(q.english){
        const char *const refs[]={"my argument","my point","this argument","this claim","that claim","our discussion","what i said","what i mean","what i'm saying","earlier statement","this point","this idea","what we discussed","the former","the latter"};
        q.scoped=any(input,refs,sizeof(refs)/sizeof(*refs));
        const char *const understand[]={"what do i mean","what i mean","what am i saying","what is my point","what i'm getting at","main point","do you follow"};
        const char *const eval[]={"evaluate","assess","validity","critique","strength","weakness","is the argument","does this make sense"};
        const char *const counter[]={"counterexample","counter-example","refute","objection","opposing example"};
        const char *const reform[]={"rephrase","put it another way","in other words","rewrite","explain my"};
        const char *const details[]={"elaborate","explain","expand","more detail"};
        if(any(input,understand,sizeof(understand)/sizeof(*understand)))q.acts|=DQ_UNDERSTAND;
        if(any(input,eval,sizeof(eval)/sizeof(*eval)))q.acts|=DQ_EVALUATE;
        if(any(input,counter,sizeof(counter)/sizeof(*counter)))q.acts|=DQ_COUNTER;
        if(any(input,reform,sizeof(reform)/sizeof(*reform)))q.acts|=DQ_REPHRASE;
        if(any(input,details,sizeof(details)/sizeof(*details)))q.acts|=DQ_ELABORATE;
        if(has(input,"the former"))q.ref=1;
        if(has(input,"the latter"))q.ref=2;
        if(q.ref&&(q.acts||has(input,"what does")||has(input,"refer to")||has(input,"何を指す")||has(input,"って何")))q.acts|=DQ_REF;else q.ref=0;
        /* Unqualified continuation of a personal situation is not a public
           factual query. Require a short exact intent, not 'how to' in
           arbitrary public questions. */
        const char *const advice[]={"what should i do","where should i start","what should i do first","what do i do next","how should i proceed"};
        for(size_t i=0;i<sizeof(advice)/sizeof(*advice);i++)if(at(input,advice[i])&&strlen(input)<=strlen(advice[i])+2){q.acts|=DQ_ADVICE;q.scoped=true;}
    }else{
        const char *const refs[]={"この主張","その主張","私の主張","僕の主張","この論","その論","この考え","その考え","この話","その話","前の話","これまでの","さっきの","先ほどの","発言の意味","言いたいこと","何が言いたい","何を言いたい","何を言って","何が問題","前者","後者","それって","その意味"};
        q.scoped=any(input,refs,sizeof(refs)/sizeof(*refs));
        const char *const understand[]={"何が言いたい","何を言いたい","何を言って","言いたいこと","意味を理解","主張の要点","何が問題","どういう意味"};
        const char *const eval[]={"妥当性","評価して","検討して","正当性","問題点","論理的に","反論して","批判して"};
        const char *const counter[]={"反例","反論","反証","例外"};
        const char *const reform[]={"言い換え","別の言い方","説明し直","整理して","文章にして"};
        const char *const details[]={"説明して","詳しく","掘り下げ"};
        if(any(input,understand,sizeof(understand)/sizeof(*understand)))q.acts|=DQ_UNDERSTAND;
        if(any(input,eval,sizeof(eval)/sizeof(*eval)))q.acts|=DQ_EVALUATE;
        if(any(input,counter,sizeof(counter)/sizeof(*counter)))q.acts|=DQ_COUNTER;
        if(any(input,reform,sizeof(reform)/sizeof(*reform)))q.acts|=DQ_REPHRASE;
        if(any(input,details,sizeof(details)/sizeof(*details)))q.acts|=DQ_ELABORATE;
        if(has(input,"前者"))q.ref=1;
        if(has(input,"後者"))q.ref=2;
        if(q.ref&&(q.acts||has(input,"what does")||has(input,"refer to")||has(input,"何を指す")||has(input,"って何")))q.acts|=DQ_REF;else q.ref=0;
        const char *const advice[]={"何から始めたら","何から始めれば","何から手を","どう進めたら","次に何をしたら","次は何をすれば","どうすればいい","どうしたらいい","最初に何を"};
        if(strlen(input)<100&&any(input,advice,sizeof(advice)/sizeof(*advice))){q.acts|=DQ_ADVICE;q.scoped=true;}
    }
    if(!q.scoped)q.acts=0;
    q.brief=has(input,q.english?"briefly":"簡潔");q.formal=has(input,q.english?"formally":"丁寧");
    return q;
}
static size_t salience(const MeaningRecord *r){
    switch(r->relation){
    case ME_DISTINCT:case ME_PURPOSE:case ME_SCOPE:case ME_NORM:case ME_IF:case ME_PRIORITY:return 8;
    case ME_CAUSE:case ME_CONTRAST:case ME_RESTATE:return 6;
    case ME_POSITION:return 5;
    case ME_ASSERT:return 3;
    default:return 1;
    }
}
static bool example(const char *s,bool en);
static const MeaningRecord *select_record(const Knowledge *k,const MeaningGraph *g,const char *input,bool en,int ref){
    const MeaningRecord *best=NULL;size_t score=0;
    for(size_t i=g->count;i>0;i--){
        const MeaningRecord *r=&g->records[i-1];if(!active(r,en)||(ref&&!r->right))continue;
        size_t age=g->turn>=r->turn?g->turn-r->turn:0;
        size_t relevance=concept_overlap(k,input,r->source);
        size_t n=salience(r)+((age<8)?(8-age)*2:0)+relevance*10;
        if(example(r->source,en)&&!ref)n=n>7?n-7:1;
        if(ref)n=(age<100?100-age:1);
        if(!best||n>score){best=r;score=n;}
    }
    return best;
}
static bool example(const char *s,bool en){return en?(at(s,"for example")||at(s,"for instance")):(at(s,"例えば")||at(s,"たとえば")||at(s,"具体例として"));}
/* Re-analyze the inside of a stated opinion. It is still that speaker's
 * position; never silently convert it into an observed external fact. */
static bool embedded(const Knowledge *k,const MeaningRecord *r,ConvPlan *p){
    *p=(ConvPlan){0};if(r->relation!=ME_POSITION||r->right)return true;
    ConvContext blank={0};return conv_parse(k,r->left,&blank,p);
}
static MeaningRelation semantic_relation(ConvRelation r){
    switch(r){
        case CV_DISTINCTION:return ME_DISTINCT;case CV_REASON:return ME_CAUSE;case CV_CONDITION:return ME_IF;
        case CV_PRIORITY:return ME_PRIORITY;case CV_PURPOSE:return ME_PURPOSE;case CV_SCOPE:return ME_SCOPE;
        case CV_CONTRAST:return ME_CONTRAST;case CV_NORM:return ME_NORM;default:return ME_POSITION;
    }
}
static bool add_related(const Knowledge *k,const MeaningGraph *g,const MeaningRecord *focus,TextPlan *p,ChatBuf *doc){
    for(size_t i=g->count;i>0&&p->n<5;i--){
        const MeaningRecord *r=&g->records[i-1];if(r==focus||!active(r,p->english))continue;
        size_t age=g->turn>=r->turn?g->turn-r->turn:0;
        bool related=concept_overlap(k,focus->source,r->source)>0;
        /* Examples immediately after an abstract claim can contain entirely
           new vocabulary. Their explicit discourse marker supplies the tie. */
        bool exemplifies=example(r->source,p->english)&&r->turn>=focus->turn&&r->turn-focus->turn<=2;
        if(!related&&!exemplifies)continue;
        if(age>12&&!related)continue;
        bool ok=exemplifies?textplan_push(p,TP_EXAMPLE,r->literal?r->literal:r->left,NULL,false):
            textplan_relation(p,r->relation,r->left,r->right,r->negative);
        if(!ok||!document(doc,r->source))return false;
    }
    return true;
}
static bool plan_evaluation(TextPlan *p,MeaningRelation rel,const char *a,const char *b,unsigned acts,bool have_example){
    bool en=p->english;
    if(acts&DQ_COUNTER){
        if(rel==ME_IF&&b){
            if(!textplan_push(p,TP_COUNTER,a,b,false))return false;
        }else if(rel==ME_DISTINCT&&b){
            if(!textplan_push(p,TP_LIMIT,en?"A counterexample to the distinction cannot be established merely by showing that both properties coexist":"区別そのものに対する反例は、両方が同時に成立する事例だけでは成立しません",NULL,false))return false;
            if(!textplan_push(p,TP_COUNTER,a,b,false))return false;
            if(!textplan_push(p,TP_LIMIT,en?"That hypothetical case tests a stronger claim that the first necessarily entails the second; it would support rather than refute the distinction":"この仮定例は「前者があれば後者も必ず成立する」という強い主張への反例であり、元の区別に対する反例ではありません",NULL,false))return false;
        }else if(rel==ME_CAUSE&&b){
            if(!textplan_push(p,TP_LIMIT,en?"A competing explanation must account for the same outcome, not merely name a different cause":"反証には、原因を別のものに置き換えるだけでなく、同じ結果が生じることを示す必要があります",NULL,false))return false;
            if(!textplan_push(p,TP_TEST,a,b,false))return false;
        }else{
            if(!textplan_push(p,TP_LIMIT,en?"A concrete refutation requires a checkable consequence that fails in a particular case; the recorded statements do not yet supply one":"具体的な反例を確定するには、この主張から導かれる検証可能な帰結と、その帰結が成立しない事例が必要です",NULL,false))return false;
        }
    }
    if(acts&DQ_EVALUATE){
        if(rel==ME_IF&&b){
            if(!textplan_push(p,TP_TEST,a,b,false))return false;
        }else if(rel==ME_DISTINCT&&b){
            if(!textplan_push(p,TP_LIMIT,have_example?(en?"The example provides a reason to examine independent variation; the general distinction still requires checking the applicable scope":"具体例は二つの能力を別々に評価する根拠候補になります。ただし、その区別を一般化できる範囲は確認が要ります"):(en?"The distinction is coherent as separate evaluation criteria, but whether they are independent in practice needs evidence":"評価軸を区別する論旨としては整合しています。ただし、実際に独立して変化するかは別に検証が必要です"),NULL,false))return false;
        }else if(rel==ME_CAUSE&&b){
            if(!textplan_push(p,TP_TEST,a,b,false))return false;
        }else{
            if(!textplan_push(p,TP_TEST,a,NULL,false))return false;
            if(!textplan_push(p,TP_LIMIT,en?"The discussion establishes what was claimed, not independent confirmation of the claim":"会話で確定しているのは主張内容であり、主張の外部的な真偽とは区別します",NULL,false))return false;
        }
    }
    return true;
}
/* General planning resources are knowledge coordinates, not prompt/answer
 * pairs. Select a known situation in the original conversation and compose
 * preparation, first action and verification independently. */
static bool advice(const Knowledge *k,const MeaningGraph *g,const MeaningRecord *focus,TextPlan *p,ChatBuf *doc){
    const char *topic=NULL;size_t best=0;
    for(size_t i=0;i<k->count;i++){
        const Fact *f=&k->facts[i];if(f->user||!same(f->relation,p->english?"action_first_en":"action_first"))continue;
        const char *label=kb_label(k,"entity",f->subject,p->english);
        for(size_t j=g->count;j>0;j--){
            const MeaningRecord *r=&g->records[j-1];if(!active(r,p->english)||g->turn-r->turn>6)continue;
            if(chat_ascii_word_match(r->source,label)){
                size_t score=(strlen(label)+10)+(6-(g->turn-r->turn))*3;
                if(score>best){best=score;topic=f->subject;}
            }
        }
    }
    if(topic){
        for(size_t i=0;i<k->count&&p->n<7;i++){
            const Fact *f=&k->facts[i];if(f->user||!same(f->subject,topic))continue;
            bool first=same(f->relation,p->english?"action_first_en":"action_first"),prep=same(f->relation,p->english?"action_prepare_en":"action_prepare"),check=same(f->relation,p->english?"action_check_en":"action_check");
            if(!first&&!prep&&!check)continue;
            if(!textplan_push(p,check?TP_CHECK:TP_NEXT,f->value,NULL,false)||!document(doc,f->document))return false;
        }
        return document(doc,focus->source);
    }
    /* If there is a stated means or a distinct criterion, reuse it.
       Otherwise give a scoped, reversible plan without pretending to know
       the missing concrete conditions. */
    if(focus->relation==ME_PURPOSE&&focus->right){
        if(!textplan_push(p,TP_NEXT,focus->right,NULL,false))return false;
    }else if(focus->relation==ME_NORM||focus->relation==ME_SCOPE){
        if(!textplan_push(p,TP_NEXT,focus->left,NULL,false))return false;
    }else{
        if(!textplan_push(p,TP_NEXT,p->english?"identify what needs to be ready first and what can wait":"今の状況で最初に必要なことと、後回しにできることを分けましょう",NULL,false))return false;
        if(!textplan_push(p,TP_NEXT,p->english?"choose one small, reversible step rather than committing to everything at once":"一度に全部を決めず、小さく実行できることを一つ選びましょう",NULL,false))return false;
    }
    if(!textplan_push(p,TP_CHECK,p->english?"whether the step actually reduces the stated obstacle":"その対応によって、挙げた問題が改善したかを確認しましょう",NULL,false))return false;
    return document(doc,focus->source);
}
static bool finish(MeaningAnswer *a,const TextPlan *p,ChatBuf *doc,bool complete){
    ChatBuf out={0};if(!textplan_render(p,&out)){free(out.s);free(doc->s);*doc=(ChatBuf){0};return false;}
    bool ok=meaning_answer_add(a,&out,doc);a->handled=true;a->complete=complete&&a->count>0&&!a->truncated;return ok;
}
bool discussion_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *a){
    *a=(MeaningAnswer){0};DRequest q=request(input);a->english=q.english;
    if(!q.acts)return true;
    const MeaningRecord *r=select_record(k,g,input,q.english,q.ref);
    if(!r){a->handled=true;a->missing_ja="参照できる会話上の主張がまだありません。";a->missing_en="There is no established statement in the current discussion to refer to.";return true;}
    TextPlan p={0};p.english=q.english;p.brief=q.brief;p.formal=q.formal;
    ChatBuf doc={0};ConvPlan inner={0};bool ok=document(&doc,r->source)&&embedded(k,r,&inner);
    MeaningRelation rel=r->relation;const char *x=r->left,*y=r->right;bool neg=r->negative;
    if(inner.count==1&&inner.frames[0].right){
        rel=semantic_relation(inner.frames[0].relation);x=inner.frames[0].left;y=inner.frames[0].right;neg=inner.frames[0].negative;
    }
    if(ok&&q.ref){
        const char *target=q.ref==1?x:y;
        if(target)ok=textplan_push(&p,TP_POSITION,target,NULL,false);
        else {a->handled=true;a->missing_ja="前者・後者の対応を一意に特定できません。";a->missing_en="The pair of referents is not uniquely established.";free(doc.s);conv_free(&inner);return true;}
    }else if(ok&&q.acts&DQ_ADVICE)ok=advice(k,g,r,&p,&doc);
    else if(ok){
        ok=textplan_relation(&p,rel,x,y,neg);
        if(ok&&(q.acts&(DQ_UNDERSTAND|DQ_REPHRASE|DQ_EVALUATE|DQ_COUNTER|DQ_ELABORATE)))ok=add_related(k,g,r,&p,&doc);
    }
    bool have_example=false;for(size_t i=0;i<p.n;i++)if(p.units[i].role==TP_EXAMPLE)have_example=true;
    if(ok)ok=plan_evaluation(&p,rel,x,y,q.acts,have_example);
    /* Countermodels are conditional constructions, not verified real-world
       counterexamples. Evaluation without independent evidence is partial. */
    bool complete=(q.acts&(DQ_COUNTER|DQ_EVALUATE))==0;
    if(ok)ok=finish(a,&p,&doc,complete);else free(doc.s);
    conv_free(&inner);if(!ok)meaning_answer_free(a);return ok;
}
bool discussion_continue(const Knowledge *k,const MeaningGraph *g,const ConvPlan *plan,MeaningAnswer *a){
    *a=(MeaningAnswer){0};a->english=plan->english;
    if(plan->contextual||plan->ambiguous||plan->count!=1||plan->act!=CV_RESPOND)return true;
    const ConvFrame *f=&plan->frames[0];TextPlan p={0};p.english=plan->english;
    ChatBuf doc={0};bool ok=true;
    if(f->relation==CV_EQUIVALENCE&&f->right){
        char *name=meaning_key(f->left),*target=meaning_key(f->right);if(!name||!target){free(name);free(target);return false;}
        for(size_t i=0;i<g->count;i++){
            const MeaningRecord *r=&g->records[i];if(!active(r,f->english)||r->relation!=ME_EQUIVALENT||!same(r->left,name)||same(r->right,target))continue;
            ChatBuf result={0};ok=cb_fmt(&result,f->english?"The naming declarations for %s conflict: %s and %s. I will not merge these subjects unless you correct the declaration.":"「%s」の別名定義が競合しています（%sと%s）。定義が訂正されるまで主体を同一視しません。",name,r->right,target)&&document(&doc,r->source)&&document(&doc,f->document)&&meaning_answer_add(a,&result,&doc);
            if(!ok){free(result.s);free(doc.s);}
            a->handled=true;a->complete=false;a->conflict=true;break;
        }
        free(name);free(target);
    }else if(f->relation==CV_REPORT&&example(f->document,f->english)){
        const MeaningRecord *prior=select_record(k,g,f->document,f->english,0);
        if(!prior)return true;
        /* Maintain the prior claim as a claim and the example as an example,
           not an additional universally quantified premise. */
        ConvPlan inner={0};ok=embedded(k,prior,&inner);
        MeaningRelation r=prior->relation;const char *x=prior->left,*y=prior->right;
        if(inner.count==1&&inner.frames[0].right){r=semantic_relation(inner.frames[0].relation);x=inner.frames[0].left;y=inner.frames[0].right;}
        if(ok)ok=textplan_relation(&p,r,x,y,prior->negative)&&textplan_push(&p,TP_EXAMPLE,f->left,NULL,false)&&document(&doc,prior->source)&&document(&doc,f->document)&&finish(a,&p,&doc,true);
        else free(doc.s);
        conv_free(&inner);
    }else if(f->relation==CV_ATTITUDE){
        ConvContext blank={0};ConvPlan inner={0};ok=conv_parse(k,f->left,&blank,&inner);
        if(ok&&inner.count==1&&inner.frames[0].right&&inner.frames[0].relation==CV_DISTINCTION){
            const ConvFrame *z=&inner.frames[0];ok=textplan_relation(&p,ME_DISTINCT,z->left,z->right,z->negative)&&document(&doc,f->document)&&finish(a,&p,&doc,true);
        }
        conv_free(&inner);
    }
    if(!ok)meaning_answer_free(a);
    return ok;
}
