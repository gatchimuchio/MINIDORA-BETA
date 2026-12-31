/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_morphx_private.h"

/* 活用面でなく日本語正準作用と原文根拠の対応を比較する。
   可能・試行・進行・命令・目的の座標は行為の達成と異なる。 */
static unsigned voice_family(MxVoice v){
    if(v==MX_ACTIVE||v==MX_PASSIVE)return 0;
    if(v==MX_CAUSATIVE||v==MX_CAUSATIVE_PASSIVE)return 1;
    return 2;
}
static bool benefit(MxAspect a){return a==MX_BENEFIT_GIVE||a==MX_BENEFIT_RECEIVE||a==MX_BENEFIT_KURU;}
static bool pred_equal(const MxMorph*a,const MxMorph*b){
    if(a->lex==b->lex)return true;
    if(strcmp(mx_predicate(a),mx_predicate(b)))return false;
    /* 貸借・授受の正準化は実際の授渡の方向座標でのみ成立。
       「貸せる」から「借りられる」への能力転写はしない。 */
    return a->voice==MX_ACTIVE&&b->voice==MX_ACTIVE&&a->mood==MX_ASSERT&&b->mood==MX_ASSERT&&a->aspect==MX_BARE&&b->aspect==MX_BARE&&a->tense==EV_PAST&&b->tense==EV_PAST&&!a->negative&&!b->negative;
}
static bool morphology(const MxMorph*q,const MxMorph*f){
    if(!pred_equal(q,f)||voice_family(q->voice)!=voice_family(f->voice)||q->mood!=f->mood||q->tense!=f->tense)return false;
    if(q->aspect==f->aspect)return true;
    return benefit(q->aspect)&&benefit(f->aspect)&&q->voice==MX_ACTIVE&&f->voice==MX_ACTIVE&&q->mood==MX_ASSERT&&q->tense==EV_PAST&&!q->negative&&!f->negative;
}
static bool filled(const MxFrame*f,MxRole r){return f->role[r].n||f->ask==(int)r;}
static bool cross_scope(const MxFrame*q,const MxFrame*f){
    /* 異なる態・授受方向を連結するのは不可欠な両当事者が
       原文/質問の格で明示された場合だけ。 */
    if(q->m.voice!=f->m.voice&&(q->m.voice==MX_PASSIVE||f->m.voice==MX_PASSIVE)){
        if(!filled(q,MX_ACTOR)||!filled(q,MX_THEME)||!filled(f,MX_ACTOR)||!filled(f,MX_THEME))return false;
    }
    if(q->m.lex!=f->m.lex){
        if(!filled(q,MX_ACTOR)||!filled(q,MX_RECIPIENT)||!filled(q,MX_THEME)||!filled(f,MX_ACTOR)||!filled(f,MX_RECIPIENT)||!filled(f,MX_THEME))return false;
    }
    if(q->m.aspect!=f->m.aspect&&benefit(q->m.aspect)){
        if(!filled(q,MX_ACTOR)||!filled(q,MX_BENEFICIARY)||!filled(f,MX_ACTOR)||!filled(f,MX_BENEFICIARY))return false;
    }
    return true;
}
bool mx_semantic_equal(const MxFrame*a,const MxFrame*b,bool ignore_negative){
    if(!morphology(&a->m,&b->m)||!cross_scope(a,b)||(!ignore_negative&&a->m.negative!=b->m.negative)||a->ask!=b->ask)return false;
    for(size_t j=0;j<MX_ROLE_MAX;j++)if(!jr_eq(a->role[j],b->role[j]))return false;
    return true;
}
bool mx_matching(const MxFrame*q,const MxFrame*f){
    if(!morphology(&q->m,&f->m)||!cross_scope(q,f))return false;
    for(size_t j=0;j<MX_ROLE_MAX;j++)if(q->role[j].n&&!jr_eq(q->role[j],f->role[j]))return false;
    return q->ask<0||(q->ask<(int)MX_ROLE_MAX&&f->role[q->ask].n);
}
static bool extra(const MxFrame*q,const MxFrame*f){
    for(size_t j=0;j<MX_ROLE_MAX;j++)if(f->role[j].n&&!q->role[j].n&&q->ask!=(int)j)return true;
    return false;
}
bool mx_query_strict(const MxFrame*q){
    return q->cleft||q->m.voice!=MX_ACTIVE||q->m.aspect!=MX_BARE||q->m.mood!=MX_ASSERT;
}
bool reading_ja_morphx_scope(const Knowledge*k,const char*q){
    MxFrame f={0};if(!q||!*q)return false;
    if(mx_frame_parse(k,jr_cspan(q),true,&f))return mx_query_strict(&f);
    /* 可能/補助動詞の形が明示され、語義や主体が未確定でも
       単純文字抽出によって実行命題へすり替えない。引用帰属や
       因果・条件グラフの問いとは作用所有を競合させない。 */
    JaReadSpan s=jr_cspan(q);bool polar=false;if(!mx_clean_sentence(&s,true,&polar))return false;
    const char*const strong[]={"ことができる","ことができます","ことができた","ことができました","ことができない","ことができません","ことができなかった","ことができませんでした",
        "させられる","させられた","させられました","させられない","せられる","せられた","せられました","せられない","てもらった","でもらった","てもらいました","てもらう","てもらいます","てあげた","であげた","てくれた","でくれた","てくれました",
        "てみた","でみた","てみました","てみる","でみる","てみます","てみない","てみません","てしまった","でしまった","てしまいました","ておいた","でおいた","ておきました","てある","てありました"};
    for(size_t j=0;j<sizeof strong/sizeof*strong;j++)if(jr_suffix(s,strong[j])&&(jr_contains(s,"は")||jr_contains(s,"が")))return true;
    return false;
}
static bool emit(Evidence*out,JaReadSpan answer,JaReadSpan proof){
    char*v=chat_slice(answer.s,answer.n),*p=chat_slice(proof.s,proof.n);
    if(!v||!p){free(v);free(p);return false;}
    bool ok=evidence_add(out,v,"提示資料（日本語の活用・態・格・相・様態・原文証拠）",p,"ja-morphx-v1");free(v);free(p);return ok;
}
bool reading_ja_morphx_status(const Knowledge*k,const char*body,const ReadIndex*index,const char*question,Evidence*out,bool*polar,bool*recognized,bool*contrary){
    (void)index;*polar=false;*contrary=false;*recognized=false;
    MxFrame q={0};
    if(!question||!mx_frame_parse(k,jr_cspan(question),true,&q)){*recognized=reading_ja_morphx_scope(k,question);return true;}
    *recognized=true;
    if(!body||!*body||out->n)return true;
    MxFrame*related=calloc(MX_SOURCE_MAX,sizeof*related);if(!related)return false;
    size_t n=0;JaReadScanner scan={body,0,false};JaReadSpan sentence;bool special=mx_query_strict(&q),ok=true;
    while(jr_next_clause(&scan,&sentence)){
        MxFrame f={0};if(!mx_frame_parse(k,sentence,false,&f)||!mx_matching(&q,&f))continue;
        if(n==MX_SOURCE_MAX){scan.incomplete=true;break;}
        if(f.relative||f.m.voice!=MX_ACTIVE||f.m.aspect!=MX_BARE||f.m.mood!=MX_ASSERT||f.m.lex!=q.m.lex)special=true;
        related[n++]=f;
    }
    /* 既存座標との重複を避けるため一般形も認識するが、ここで
       元の原文一致を証拠として検証した結果だけを返す。 */
    (void)special;
    JaReadSpan value={0},proof={0};bool have=false,conflict=false;
    if(!scan.incomplete){
        for(size_t j=0;j<n&&!conflict;j++){
            const MxFrame*f=related+j;
            for(size_t h=0;h<n;h++)if(f->m.negative!=related[h].m.negative&&mx_semantic_equal(f,related+h,true)){conflict=true;break;}
            if(conflict)break;
            if(f->m.negative&&extra(&q,f))continue;
            JaReadSpan answer={0};
            if(q.ask==MX_POLAR)answer=jr_cspan(q.m.negative==f->m.negative?"一致":"反証");
            else if(q.m.negative==f->m.negative)answer=f->role[q.ask];
            if(!answer.n)continue;
            if(have&&!jr_eq(value,answer))conflict=true;
            else if(!have){have=true;value=answer;proof=f->proof;}
        }
        if(conflict)*contrary=true;
        else if(have){ok=emit(out,value,proof);if(ok)*polar=q.ask==MX_POLAR;}
    }
    free(related);return ok;
}
