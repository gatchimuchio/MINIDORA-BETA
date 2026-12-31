/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_quant.h"

/* 集合を有限・列挙完結資料として解釈する。単なる部分列挙や「など」から
   補集合・非所属・全称命題を推定しない。 */
typedef struct {JqSpan items[JQ_COUNT_MAX];size_t n;} JsElements;
typedef struct {char key[JQ_COORD_MAX];JsElements elems;JqSpan source;bool found,blocked;} JsSet;
typedef enum {JS_LIST,JS_UNION,JS_INTERSECTION,JS_DIFF,JS_SYMDIFF,JS_SUBSET,JS_EQUAL,JS_DISJOINT,JS_MEMBER} JsOp;
typedef struct {JsOp op;JsSet a,b;JqSpan item;bool count,second;} JsQuery;

static bool js_item(JqSpan s){
    long double x;JqSpan rest;
    return jq_coord(s)||(jq_number(s,&x,&rest)&&!jq_len(rest));
}
static bool js_eq(JqSpan a,JqSpan b){
    if(jq_eq(a,b))return true;
    long double x,y;JqSpan ax,bx;
    return jq_number(a,&x,&ax)&&!jq_len(ax)&&jq_number(b,&y,&bx)&&!jq_len(bx)&&x==y;
}
static bool js_contains(const JsElements*s,JqSpan x){
    for(size_t j=0;j<s->n;j++)if(js_eq(s->items[j],x))return true;
    return false;
}
static bool js_add(JsElements*s,JqSpan x){
    if(!js_item(x))return false;
    if(js_contains(s,x))return true;
    if(s->n==JQ_COUNT_MAX)return false;
    s->items[s->n++]=x;return true;
}
static bool js_subset(const JsElements*a,const JsElements*b){
    for(size_t j=0;j<a->n;j++)if(!js_contains(b,a->items[j]))return false;
    return true;
}
static bool js_equal(const JsElements*a,const JsElements*b){return a->n==b->n&&js_subset(a,b);}
static bool js_parse_list(JqSpan s,JsElements*out){
    static const char*const bad[]={"など","等々","その他","ほか","他にも","一部","例として","代表","含む","含まれる","少なくとも","複数","いくつか",NULL};
    for(size_t i=0;bad[i];i++)if(jq_find(s,bad[i]))return false;
    s=jq_assertion(s);bool wrapped=false;
    if(jq_is(s,"空集合")||jq_is(s,"なし")||jq_is(s,"無し")||jq_is(s,"存在しない"))return true;
    if((jq_starts(s,"{")&&jq_ends(s,"}"))||(jq_starts(s,"[")&&jq_ends(s,"]"))){s.a++;s.z--;wrapped=true;}
    else if((jq_starts(s,"｛")&&jq_ends(s,"｝"))||(jq_starts(s,"［")&&jq_ends(s,"］"))){s.a+=3;s.z-=3;wrapped=true;}
    s=jq_trim(s);
    if(!jq_len(s))return wrapped;
    const char*const delim[]={"、","，",",","・","と",NULL};
    const char*p=s.a;
    while(p<s.z){
        JqSpan tail={p,s.z};const char*z=NULL;size_t step=0;
        for(size_t j=0;delim[j];j++){
            const char*x=jq_find(tail,delim[j]);if(x&&(!z||x<z)){z=x;step=strlen(delim[j]);}
        }
        JqSpan item=jq_trim((JqSpan){p,z?z:s.z});
        if(!js_add(out,item))return false;
        if(!z)break;
        p=z+step;if(p>=s.z)return false;
    }
    return true;
}
static bool js_identity(JqSpan s,char key[JQ_COORD_MAX]){return jq_coord(s)&&jq_copy(s,key,JQ_COORD_MAX);}
static bool js_source(JqSpan s,char key[JQ_COORD_MAX],JqSpan*vals){
    JqSpan lhs,rhs;
    if(!jq_split(s,"は",&lhs,&rhs))return false;
    bool named=jq_cut_suffix(&lhs,"の全要素")||jq_cut_suffix(&lhs,"の要素")||jq_cut_suffix(&lhs,"の全構成員")||jq_cut_suffix(&lhs,"の構成員")||jq_cut_suffix(&lhs,"のメンバー");
    if(!named&&!jq_starts(lhs,"集合")&&!jq_starts(rhs,"{")&&!jq_starts(rhs,"｛"))return false;
    if(!js_identity(lhs,key))return false;
    *vals=rhs;return true;
}
static void js_observe(JsSet*s,const char*key,JqSpan val,JqClause c){
    if(!s->key[0]||strcmp(s->key,key))return;
    JsElements e={0};
    if((jq_risky(c.text)&&!jq_is(jq_assertion(val),"存在しない"))||!js_parse_list(val,&e)){s->blocked=true;return;}
    if(s->found){if(!js_equal(&s->elems,&e))s->blocked=true;}
    else{s->elems=e;s->source=c.proof;s->found=true;}
}
static bool js_collect(const char*body,JsQuery*r){
    JqScan scan={body,NULL,0,false};JqClause c;
    while(jq_next(&scan,&c)){
        char key[JQ_COORD_MAX];JqSpan val;
        if(!js_source(c.text,key,&val))continue;
        js_observe(&r->a,key,val,c);
        if(r->second)js_observe(&r->b,key,val,c);
    }
    return !scan.invalid&&r->a.found&&!r->a.blocked&&(!r->second||(r->b.found&&!r->b.blocked));
}
static bool js_pair(JsQuery*r,JqSpan x,JqSpan y){
    if(jq_eq(x,y)||!js_identity(x,r->a.key)||!js_identity(y,r->b.key))return false;
    r->second=true;return true;
}
static bool js_count_query(JqSpan x){
    return jq_is(x,"何個")||jq_is(x,"何人")||jq_is(x,"何件")||jq_is(x,"いくつ")||jq_is(x,"何つ")||jq_is(x,"何")||jq_is(x,"何要素");
}
static bool js_value_query(JqSpan x){return jq_is(x,"何")||jq_is(x,"何々")||jq_is(x,"どれ")||jq_is(x,"誰")||jq_is(x,"どの要素")||jq_is(x,"どのメンバー")||jq_is(x,"いくつ")||!jq_len(x);}
static bool js_parse(const char*q,JsQuery*r){
    JqSpan query=jq_question(q),lhs,rhs,a,b;
    if(!jq_split(query,"は",&lhs,&rhs))return false;
    if(jq_cut_suffix(&rhs,"の部分集合")||jq_cut_suffix(&rhs,"に含まれる集合")){
        r->op=JS_SUBSET;return js_pair(r,lhs,rhs);
    }
    if(jq_is(rhs,"互いに素")||jq_is(rhs,"共通要素がない")){
        r->op=JS_DISJOINT;return jq_split(lhs,"と",&a,&b)&&js_pair(r,a,b);
    }
    if(jq_is(rhs,"同じ集合")||jq_is(rhs,"等しい集合")){
        r->op=JS_EQUAL;return jq_split(lhs,"と",&a,&b)&&js_pair(r,a,b);
    }
    if(jq_cut_suffix(&rhs,"と同じ集合")||jq_cut_suffix(&rhs,"と等しい集合")){
        r->op=JS_EQUAL;return js_pair(r,lhs,rhs);
    }
    /* 明示された有限集合への所属。 */
    JqSpan m=rhs;
    if(jq_cut_suffix(&m,"に含まれる")||jq_cut_suffix(&m,"に含まれ")||jq_cut_suffix(&m,"の要素")||jq_cut_suffix(&m,"に属する")||jq_cut_suffix(&m,"に属し")){
        if(!js_item(lhs)||!js_identity(m,r->a.key))return false;
        r->op=JS_MEMBER;r->item=lhs;return true;
    }
    if(jq_cut_suffix(&lhs,"の要素数")||jq_cut_suffix(&lhs,"の要素の数")||jq_cut_suffix(&lhs,"のメンバー数")||jq_cut_suffix(&lhs,"の構成員数"))r->count=true;
    struct {const char *suffix;JsOp op;} ops[]={
        {"の和集合",JS_UNION},{"の合併集合",JS_UNION},{"の積集合",JS_INTERSECTION},{"の共通部分",JS_INTERSECTION},
        {"の共通要素",JS_INTERSECTION},{"の対称差",JS_SYMDIFF},{"の差集合",JS_DIFF}
    };
    for(size_t j=0;j<sizeof ops/sizeof*ops;j++){
        JqSpan lhs2=lhs;
        if(jq_cut_suffix(&lhs2,"の数"))r->count=true;
        if(!jq_cut_suffix(&lhs2,ops[j].suffix))continue;
        r->op=ops[j].op;
        /* 差集合は左から右を除く向きが明確な表現だけで採用する。 */
        if(r->op==JS_DIFF){
            if(!jq_split(lhs2,"から",&a,&b))return false;
        }else if(!jq_split(lhs2,"と",&a,&b))return false;
        if(r->count?!js_count_query(rhs):!js_value_query(rhs)){
            if(!r->count&&js_count_query(rhs))r->count=true;else return false;
        }
        return js_pair(r,a,b);
    }
    JqSpan tmp=lhs;
    if(jq_cut_suffix(&tmp,"を除いた要素")||jq_cut_suffix(&tmp,"を除いた集合")){
        if(!jq_split(tmp,"から",&a,&b))return false;
        r->op=JS_DIFF;r->count=r->count||(js_count_query(rhs)&&!jq_is(rhs,"何"));
        return (r->count?js_count_query(rhs):js_value_query(rhs))&&js_pair(r,a,b);
    }
    r->op=JS_LIST;
    if(!r->count&&!(jq_cut_suffix(&lhs,"の要素")||jq_cut_suffix(&lhs,"の全要素")||jq_cut_suffix(&lhs,"の構成員")||jq_cut_suffix(&lhs,"のメンバー")))return false;
    return (r->count?js_count_query(rhs):js_value_query(rhs))&&js_identity(lhs,r->a.key);
}
static bool js_output(JsQuery*r,char answer[CHAT_TEXT_MAX],bool*polar){
    const JsElements*a=&r->a.elems,*b=&r->b.elems;JsElements result={0};
    bool truth=false;*polar=false;
    switch(r->op){
    case JS_SUBSET:truth=js_subset(a,b);*polar=true;break;
    case JS_EQUAL:truth=js_equal(a,b);*polar=true;break;
    case JS_MEMBER:truth=js_contains(a,r->item);*polar=true;break;
    case JS_DISJOINT:
        truth=true;for(size_t j=0;j<a->n;j++)if(js_contains(b,a->items[j]))truth=false;
        *polar=true;break;
    case JS_LIST:result=*a;break;
    case JS_UNION:
        result=*a;for(size_t j=0;j<b->n;j++)if(!js_add(&result,b->items[j]))return false;break;
    case JS_INTERSECTION:case JS_DIFF:case JS_SYMDIFF:
        for(size_t j=0;j<a->n;j++){
            bool included=js_contains(b,a->items[j]);
            if((r->op==JS_INTERSECTION)==included&&!js_add(&result,a->items[j]))return false;
        }
        if(r->op==JS_SYMDIFF)for(size_t j=0;j<b->n;j++)if(!js_contains(a,b->items[j])&&!js_add(&result,b->items[j]))return false;
        break;
    default:return false;
    }
    if(*polar){strcpy(answer,truth?"一致":"反証");return true;}
    if(r->count){int n=snprintf(answer,CHAT_TEXT_MAX,"%zu",result.n);return n>0&&n<CHAT_TEXT_MAX;}
    if(!result.n){strcpy(answer,"なし");return true;}
    size_t used=0;
    for(size_t j=0;j<result.n;j++){
        size_t len=jq_len(result.items[j]),comma=j?3:0;
        if(len+comma>=CHAT_TEXT_MAX-used)return false;
        if(comma){memcpy(answer+used,"、",3);used+=3;}
        memcpy(answer+used,result.items[j].a,len);used+=len;
    }
    answer[used]=0;return true;
}
bool reading_ja_quant_set(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;if(out->n||!jq_safe(body,q))return true;
    JsQuery r={0};if(!js_parse(q,&r)||!js_collect(body,&r))return true;
    char answer[CHAT_TEXT_MAX];bool p=false;if(!js_output(&r,answer,&p))return true;
    JqSpan proof=jq_proof_union(r.a.source,r.b.source);
    return jq_evidence(out,answer,proof,"提示資料（日本語の有限集合・所属・集合演算）","reading-ja-set-v1",polar,p);
}

bool reading_ja_quant_set_scope(const char*q){
    if(!q||!jq_japanese(q)||strlen(q)>CHAT_QUERY_MAX)return false;
    JsQuery r={0};return js_parse(q,&r);
}
