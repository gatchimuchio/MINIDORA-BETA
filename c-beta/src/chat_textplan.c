/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Composition is driven by rhetorical and semantic roles. Clause contents
 * are not inferred from grammatical fluency; a source claim is still a
 * source claim, a hypothesis remains hypothetical, a proposal is not a fact. */
bool textplan_push(TextPlan *p,TextRole role,const char *a,const char *b,bool negative){
    if(!a||!*a||p->n==TEXTPLAN_MAX)return false;
    for(size_t i=0;i<p->n;i++){
        const TextUnit *u=&p->units[i];
        if(u->role==role&&u->negative==negative&&chat_equal(u->a,a)&&((!u->b&&!b)||(u->b&&b&&chat_equal(u->b,b))))return true;
    }
    p->units[p->n++]=(TextUnit){role,a,b,negative};return true;
}
bool textplan_relation(TextPlan *p,MeaningRelation relation,const char *a,const char *b,bool negative){
    TextRole role=TP_POSITION;
    switch(relation){
        case ME_CAUSE:role=TP_CAUSE;break;case ME_IF:role=TP_CONDITION;break;
        case ME_DISTINCT:role=TP_DISTINCT;break;case ME_PRIORITY:role=TP_PRIORITY;break;
        case ME_PURPOSE:role=TP_PURPOSE;break;case ME_SCOPE:role=TP_SCOPE;break;
        case ME_CONTRAST:role=TP_CONTRAST;break;case ME_SEQUENCE:role=TP_SEQUENCE;break;
        case ME_EQUIVALENT:role=TP_ALIAS;break;case ME_NORM:role=TP_REQUIRE;break;
        default:break;
    }
    return textplan_push(p,role,a,b,negative);
}
static bool punct(ChatBuf *b,bool en){
    if(!b->n)return true;
    const char *s=b->s;size_t n=b->n;
    if(s[n-1]=='.'||s[n-1]=='?'||s[n-1]=='!'||(n>=3&&(!strcmp(s+n-3,"。")||!strcmp(s+n-3,"？")||!strcmp(s+n-3,"！"))))return true;
    return cb_add(b,en?".":"。");
}
static bool realize(const TextPlan *p,const TextUnit *u,ChatBuf *out){
    const char *a=u->a,*b=u->b;bool en=p->english;
    switch(u->role){
        case TP_CAUSE:
            if(b)return cb_fmt(out,en?"The stated reason for %s is %s":"%sという理由から、%sという結論を出している",en?b:a,en?a:b);
            break;
        case TP_CONDITION:
            if(b)return cb_fmt(out,en?"If %s, then %s, under the stated condition":"%sなら、%sという条件付きの関係です",a,b);
            break;
        case TP_DISTINCT:
            if(b)return cb_fmt(out,en?"%s and %s are being treated as distinct criteria; their entailment relationship needs separate evidence":"%sと%sは別の評価対象です。両者の含意関係は別に根拠を確かめる必要があります",a,b);
            break;
        case TP_PRIORITY:
            if(b)return cb_fmt(out,en?"The criterion is to prioritize %s over %s":"%sより%sを優先するという基準です",en?b:a,en?a:b);
            break;
        case TP_PURPOSE:
            if(b)return cb_fmt(out,en?"The aim is %s; %s is the stated means":"目的は%sで、そのための手段が%sです",a,b);
            break;
        case TP_SCOPE:return cb_fmt(out,en?"The requirement is limited to %s":"求めていることは%sに限られます",a);
        case TP_CONTRAST:
            if(b)return cb_fmt(out,en?"Although %s, the other stated consideration is %s":"%sという点がある一方、%sという点もある",a,b);
            break;
        case TP_EXAMPLE:
            if(!en&&!strncmp(a,"例えば、",strlen("例えば、")))a+=strlen("例えば、");
            else if(!en&&!strncmp(a,"たとえば、",strlen("たとえば、")))a+=strlen("たとえば、");
            return cb_fmt(out,en?"The example supplies a case to examine: %s":"具体例として挙げられたのは、%sという場合です",a);
        case TP_SEQUENCE:
            if(b)return cb_fmt(out,en?"The described sequence is %s, followed by %s":"%sの後に%sという経過です",a,b);
            break;
        case TP_ALIAS:
            if(b)return cb_fmt(out,en?"Here %s is used as a name for %s":"この会話では%sを%sの別名として扱います",a,b);
            break;
        case TP_REQUIRE:
            return cb_fmt(out,u->negative?(en?"The stated constraint excludes %s":"%sは要求していません"):(en?"The stated requirement is %s":"必要条件として挙げているのは%sです"),a);
        case TP_COUNTER:
            if(b)return cb_fmt(out,en?"A hypothetical countermodel would have %s hold while %s fails. Its real-world existence still needs evidence":"反例の成立条件は、%sが成立する一方で、%sが成立しない場合です。実際にその例が存在するかは別に確かめる必要があります",a,b);
            break;
        case TP_TEST:
            if(b)return cb_fmt(out,en?"Test whether %s still holds when %s changes; that determines the scope of the argument":"%sが変化した場合も%sが成立するかを検証すると、論旨の適用範囲を判断できます",en?b:a,en?a:b);
            return cb_fmt(out,en?"The premise to verify is %s":"検証すべき前提は%sです",a);
        case TP_NEXT:
            return cb_fmt(out,en?"A practical next step is: %s":"次の行動としては、%s",a);
        case TP_CHECK:
            return cb_fmt(out,en?"Check the result by: %s":"結果の確認は、%s",a);
        case TP_LIMIT:return cb_fmt(out,"%s",a);
        case TP_RAW:return cb_add(out,a);
        default:break;
    }
    return cb_fmt(out,u->negative?(en?"The statement denies %s":"%sを否定する発言です"):(en?"The stated position is %s":"示されている立場は%sです"),a);
}
bool textplan_render(const TextPlan *p,ChatBuf *out){
    for(size_t i=0;i<p->n;i++){
        const TextUnit *u=&p->units[i];
        if(i){
            const TextUnit *prior=&p->units[i-1];
            bool section=u->role==TP_COUNTER||u->role==TP_NEXT||u->role==TP_TEST||u->role==TP_LIMIT;
            if(!cb_add(out,p->brief?(p->english?" ":""):(section&&u->role!=prior->role?"\n\n":(p->english?" ":"\n"))))return false;
        }
        if(!realize(p,u,out)||!punct(out,p->english))return false;
    }
    return !out->failed;
}
