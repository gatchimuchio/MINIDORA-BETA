/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_quant.h"
#include <float.h>

/* 数量座標を原文の対象・属性・作用に束縛して、独立して観測する。 */
typedef struct {char key[JQ_COORD_MAX];JqMeasure value;JqSpan source;bool found,blocked;} JqFact;
typedef struct {JqFact v[16];size_t n;} JqFacts;
typedef enum {JM_LOOKUP,JM_SUM,JM_DIFF,JM_AVG,JM_RATIO,JM_SHARE,JM_MAX,JM_MIN,JM_EQ,JM_NE,JM_GT,JM_GE,JM_LT,JM_LE,JM_DIRECTIONAL_DIFF,JM_COLON_RATIO,JM_COMBINED_SHARE} JmOp;
typedef struct {JmOp op;JqFacts facts;const char *unit;JqMeasure literal;bool has_literal;int direction;} JmRequest;

static bool coord_pair(JqSpan left,JqSpan right,char key[JQ_COORD_MAX]){
    if(!jq_coord(left)||!jq_coord(right))return false;
    return jq_join_key(left,right,key);
}
static bool source_coordinate(JqSpan s,char key[JQ_COORD_MAX],JqSpan*val){
    JqSpan lhs,rhs,a,b;
    const char *markers[]={"には","では","は",NULL};
    for(size_t j=0;markers[j];j++){
        if(!jq_split(s,markers[j],&lhs,&rhs))continue;
        JqSpan noun,number;
        bool loc=j<2;
        if(jq_split(rhs,"が",&noun,&number)){
            if(loc){
                if(!(jq_cut_suffix(&number,"あります")||jq_cut_suffix(&number,"ある")||jq_cut_suffix(&number,"います")||jq_cut_suffix(&number,"いる")))return false;
            }
            if(!coord_pair(lhs,noun,key))return false;
            *val=jq_assertion(number);return true;
        }
        if(!loc&&jq_split(rhs,"を",&noun,&number)&&
          (jq_cut_suffix(&number,"持っている")||jq_cut_suffix(&number,"持っています")||jq_cut_suffix(&number,"所持している")||jq_cut_suffix(&number,"所持しています"))){
            if(!coord_pair(lhs,noun,key))return false;
            *val=number;return true;
        }
        if(loc)return false;
        if(!jq_coord(lhs)||!jq_copy(lhs,key,JQ_COORD_MAX))return false;
        *val=jq_assertion(rhs);return true;
    }
    /* 表形式の明示属性 = 値。片側を独立座標として保持する。 */
    if(jq_split(s,"：",&a,&b)||jq_split(s,":",&a,&b)||jq_split(s,"＝",&a,&b)||jq_split(s,"=",&a,&b)){
        if(!jq_coord(a)||!jq_copy(a,key,JQ_COORD_MAX))return false;
        *val=jq_assertion(b);return true;
    }
    return false;
}
static bool collect(const char*body,JqFacts*f){
    JqScan sc={body,NULL,0,false};JqClause c;
    while(jq_next(&sc,&c)){
        char key[JQ_COORD_MAX];JqSpan val;
        if(!source_coordinate(c.text,key,&val))continue;
        for(size_t j=0;j<f->n;j++){
            JqFact*x=f->v+j;if(strcmp(x->key,key))continue;
            JqMeasure measure={0};
            if(jq_risky(c.text)||!jq_measure(val,&measure)){x->blocked=true;continue;}
            if(x->found){
                if(!jq_same_measure(&x->value,&measure))x->blocked=true;
            }else{x->value=measure;x->source=c.proof;x->found=true;}
        }
    }
    if(sc.invalid)return false;
    for(size_t j=0;j<f->n;j++)if(!f->v[j].found||f->v[j].blocked)return false;
    return f->n>0;
}
static bool add_key(JqFacts*f,JqSpan key){
    if(f->n==16||!jq_coord(key))return false;
    char b[JQ_COORD_MAX];if(!jq_copy(key,b,sizeof b))return false;
    for(size_t i=0;i<f->n;i++)if(!strcmp(b,f->v[i].key))return false;
    memcpy(f->v[f->n++].key,b,strlen(b)+1);return true;
}
static bool add_combined(JqFacts*f,JqSpan a,JqSpan b){
    char k[JQ_COORD_MAX];return jq_join_key(a,b,k)&&add_key(f,jq_span(k));
}
static bool split_at_last(JqSpan s,const char*sep,JqSpan*a,JqSpan*b){
    size_t len=strlen(sep);const char*p=s.a,*last=NULL;
    for(;p&&p<s.z;){
        const char*j=jq_find((JqSpan){p,s.z},sep);if(!j)break;last=j;p=j+len;
    }
    if(!last)return false;
    *a=jq_trim((JqSpan){s.a,last});*b=jq_trim((JqSpan){last+len,s.z});
    return jq_len(*a)&&jq_len(*b);
}
/* AとBの数量 / Aの数量とBの数量 / A、B、Cの数量。
 * 名称内の接続語で分割不能、属性の共有が曖昧なら採用しない。 */
static bool groups(JqSpan expr,JqFacts*f){
    const char *first=jq_find(expr,"と"),*comma=jq_find(expr,"、");
    if(!first||(comma&&comma<first))first=comma;
    if(!first)return false;
    const char*prop=jq_find(expr,"の");JqSpan common={0};
    if(prop&&prop>first){
        JqSpan actors,property;
        if(!split_at_last(expr,"の",&actors,&property)||jq_find(actors,"の"))return false;
        common=property;expr=actors;
    }
    const char*start=expr.a;
    while(start<expr.z){
        JqSpan tail={start,expr.z};
        const char*a=jq_find(tail,"と"),*b=jq_find(tail,"、");
        if(!a||(b&&b<a))a=b;
        JqSpan one=jq_trim((JqSpan){start,a?a:expr.z});
        if(jq_len(common)?!add_combined(f,one,common):!add_key(f,one))return false;
        if(!a)break;
        start=a+3;if(start>=expr.z)return false;
    }
    return f->n>=2;
}
static bool query_unit(JqSpan s,const char**out){
    s=jq_trim(s);
    if(!jq_len(s)||jq_is(s,"いくつ")||jq_is(s,"どれくらい")||jq_is(s,"どのくらい")||jq_is(s,"何")){*out=NULL;return true;}
    if(jq_starts(s,"何"))s.a+=3;
    else return false;
    *out=jq_unit(s);return *out!=NULL;
}
static bool comparison_word(JqSpan*s,int*direction){
    static const struct {const char *text;int dir;} forms[]={
        {"多い",1},{"大きい",1},{"長い",1},{"高い",1},{"重い",1},{"広い",1},{"速い",1},
        {"少ない",-1},{"小さい",-1},{"短い",-1},{"低い",-1},{"軽い",-1},{"狭い",-1},{"遅い",-1}
    };
    for(size_t j=0;j<sizeof forms/sizeof*forms;j++)if(jq_cut_suffix(s,forms[j].text)){*direction=forms[j].dir;return true;}
    return false;
}
static bool equality_word(JqSpan*s,JmOp*op){
    if(jq_cut_suffix(s,"等しい")||jq_cut_suffix(s,"同じ")||jq_cut_suffix(s,"一致する")){*op=JM_EQ;return true;}
    if(jq_cut_suffix(s,"異なる")||jq_cut_suffix(s,"違う")){*op=JM_NE;return true;}
    return false;
}
static bool parse_request(const char*q,JmRequest*r){
    JqSpan query=jq_question(q),lhs,rhs,left,right;
    if(!jq_split(query,"は",&lhs,&rhs)){
        /* AはBを何本持っている、を疑問形から独立所持座標へ再構成。 */
        return false;
    }
    JqSpan noun,tail;
    if(jq_split(rhs,"を",&noun,&tail)&&
       (jq_cut_suffix(&tail,"持っている")||jq_cut_suffix(&tail,"持ってい")||jq_cut_suffix(&tail,"所持している")||jq_cut_suffix(&tail,"所持してい"))){
        if(query_unit(tail,&r->unit)){r->op=JM_LOOKUP;return add_combined(&r->facts,lhs,noun);}
        if(jq_measure(tail,&r->literal)){r->op=JM_EQ;r->has_literal=true;return add_combined(&r->facts,lhs,noun);}
        return false;
    }
    if(jq_split(rhs,"が",&noun,&tail)){
        JqSpan owner=lhs;
        bool location=jq_cut_suffix(&owner,"に")||jq_cut_suffix(&owner,"で");
        if(location)(void)(jq_cut_suffix(&tail,"ある")||jq_cut_suffix(&tail,"あり")||jq_cut_suffix(&tail,"いる")||jq_cut_suffix(&tail,"い"));
        if(query_unit(tail,&r->unit)){
            r->op=JM_LOOKUP;return add_combined(&r->facts,owner,noun);
        }
        if(jq_measure(tail,&r->literal)){
            r->op=JM_EQ;r->has_literal=true;return add_combined(&r->facts,owner,noun);
        }
    }
    /* 左右を明示した比率。分母と分子は交換しない。 */
    if(jq_cut_suffix(&rhs,"の何倍")){
        r->op=JM_RATIO;return add_key(&r->facts,lhs)&&add_key(&r->facts,rhs);
    }
    if(jq_cut_suffix(&rhs,"の何パーセント")||jq_cut_suffix(&rhs,"の何％")||jq_cut_suffix(&rhs,"の何%")){
        r->op=JM_SHARE;return add_key(&r->facts,lhs)&&add_key(&r->facts,rhs);
    }
    if(jq_cut_suffix(&rhs,"の何割")){
        r->op=JM_SHARE;r->unit="割";return add_key(&r->facts,lhs)&&add_key(&r->facts,rhs);
    }
    if(jq_split(rhs,"より",&left,&right)){
        if(!comparison_word(&right,&r->direction))return false;
        if(jq_len(right)){
            r->op=JM_DIRECTIONAL_DIFF;if(!query_unit(right,&r->unit))return false;
        }else r->op=r->direction>0?JM_GT:JM_LT;
        return add_key(&r->facts,lhs)&&add_key(&r->facts,left);
    }
    JqSpan eq=rhs;JmOp eqop=JM_LOOKUP;
    if(equality_word(&eq,&eqop)&&jq_cut_suffix(&eq,"と")){
        r->op=eqop;return add_key(&r->facts,lhs)&&add_key(&r->facts,eq);
    }
    /* 明示範囲に対する肯否。出典の範囲値そのものを一点とはみなさない。 */
    JqSpan bound=rhs;
    if(jq_cut_suffix(&bound,"以上"))r->op=JM_GE;
    else if(jq_cut_suffix(&bound,"以下"))r->op=JM_LE;
    else if(jq_cut_suffix(&bound,"未満"))r->op=JM_LT;
    else if(jq_cut_suffix(&bound,"を超える"))r->op=JM_GT;
    else if(jq_starts(bound,"ちょうど")){bound.a+=12;r->op=JM_EQ;}
    else r->op=JM_LOOKUP;
    if(r->op!=JM_LOOKUP){r->has_literal=true;return add_key(&r->facts,lhs)&&jq_measure(bound,&r->literal);}
    if(!jq_starts(rhs,"何")&&jq_measure(rhs,&r->literal)){
        r->op=JM_EQ;r->has_literal=true;return add_key(&r->facts,lhs);
    }
    /* 選択比較。共通属性の省略を一箇所だけ補い、対象名を取り違えない。 */
    if(jq_starts(rhs,"どちらが")||jq_starts(rhs,"どれが")){
        right=rhs;right.a+=jq_starts(rhs,"どちらが")?12:9;
        if(!comparison_word(&right,&r->direction)||jq_len(right))return false;
        r->op=r->direction>0?JM_MAX:JM_MIN;
        (void)jq_cut_suffix(&lhs,"で");
        return groups(lhs,&r->facts);
    }
    if(jq_starts(rhs,"どちらの")||jq_starts(rhs,"どれの")){
        rhs.a+=jq_starts(rhs,"どちらの")?12:9;
        if(!comparison_word(&rhs,&r->direction)||!jq_cut_suffix(&rhs,"が"))return false;
        (void)jq_cut_suffix(&lhs,"で");
        JqFacts a={0};if(!groups(lhs,&a))return false;
        for(size_t j=0;j<a.n;j++)if(!add_combined(&r->facts,jq_span(a.v[j].key),rhs))return false;
        r->op=r->direction>0?JM_MAX:JM_MIN;return true;
    }
    /* 明示された集約作用は最後の名詞から切り離す。 */
    struct {const char*end;JmOp op;} ops[]={
        {"の合計",JM_SUM},{"の総和",JM_SUM},{"の合算",JM_SUM},{"の平均",JM_AVG},
        {"の差",JM_DIFF},{"の差分",JM_DIFF},{"の比",JM_COLON_RATIO},{"の比率",JM_COLON_RATIO}
    };
    for(size_t i=0;i<sizeof ops/sizeof*ops;i++){
        JqSpan x=lhs;if(!jq_cut_suffix(&x,ops[i].end))continue;
        if(!groups(x,&r->facts))return false;
        r->op=ops[i].op;
        if((r->op==JM_DIFF||r->op==JM_COLON_RATIO)&&r->facts.n!=2)return false;
        if(r->op==JM_COLON_RATIO){return jq_is(rhs,"いくつ")||jq_is(rhs,"何")||jq_is(rhs,"どれくらい")||jq_is(rhs,"どのくらい");}
        return query_unit(rhs,&r->unit);
    }
    r->op=JM_LOOKUP;
    if(jq_ends(lhs,"には"))lhs.z-=6;
    return add_key(&r->facts,lhs)&&query_unit(rhs,&r->unit);
}
static int order(long double a,long double b){
    long double tol=8*LDBL_EPSILON*fmaxl(1.0L,fmaxl(fabsl(a),fabsl(b)));
    return fabsl(a-b)<=tol?0:a>b?1:-1;
}
static uint64_t gcd64(uint64_t a,uint64_t b){while(b){uint64_t r=a%b;a=b;b=r;}return a;}
static bool actor_name(const JqFacts*f,size_t n,char result[128]){
    JqSpan key=jq_span(f->v[n].key),actor,prop;
    if(split_at_last(key,"の",&actor,&prop)){
        for(size_t j=0;j<f->n;j++){
            JqSpan other,p;
            if(!split_at_last(jq_span(f->v[j].key),"の",&other,&p)||!jq_eq(p,prop))return jq_copy(key,result,128);
        }
        return jq_copy(actor,result,128);
    }
    return jq_copy(key,result,128);
}
static bool compute_request(JmRequest*r,char ans[128],bool*polar){
    JqFacts*f=&r->facts;JqMeasure*m=&f->v[0].value;
    const char*unit=m->unit;
    if(r->unit&&r->op!=JM_SHARE&&r->op!=JM_RATIO)unit=r->unit;
    long double vals[16];
    for(size_t j=0;j<f->n;j++){
        if(!jq_comparable(m,&f->v[j].value)||!jq_convert(&f->v[j].value,unit,vals+j))return false;
    }
    if(r->has_literal){
        if(!jq_comparable(m,&r->literal)||!jq_convert(&r->literal,unit,vals+1))return false;
    }
    if(m->affine&&(r->op==JM_SUM||r->op==JM_RATIO||r->op==JM_SHARE||r->op==JM_COLON_RATIO))return false;
    bool truth=false;
    switch(r->op){
    case JM_LOOKUP:return jq_format(vals[0],unit,ans);
    case JM_SUM:case JM_AVG:{
        long double sum=0;for(size_t j=0;j<f->n;j++)sum+=vals[j];
        return jq_format(r->op==JM_AVG?sum/f->n:sum,unit,ans);
    }
    case JM_DIFF:return jq_format(fabsl(vals[0]-vals[1]),unit,ans);
    case JM_DIRECTIONAL_DIFF:{
        long double d=(vals[0]-vals[1])*r->direction;
        return order(d,0)>0&&jq_format(d,unit,ans);
    }
    case JM_RATIO:return jq_ratio(vals[0],vals[1],1,"倍",ans);
    case JM_SHARE:return jq_ratio(vals[0],vals[1],r->unit?10:100,r->unit?r->unit:"%",ans);
    case JM_COLON_RATIO:{
        if(vals[0]<0||vals[1]<=0||vals[0]>1e12L||vals[1]>1e12L||floorl(vals[0])!=vals[0]||floorl(vals[1])!=vals[1])return false;
        uint64_t a=(uint64_t)vals[0],b=(uint64_t)vals[1],g=gcd64(a,b);
        int n=snprintf(ans,128,"%llu:%llu",(unsigned long long)(a/g),(unsigned long long)(b/g));return n>0&&n<128;
    }
    case JM_MAX:case JM_MIN:{
        size_t best=0;bool tie=false;int d=r->op==JM_MAX?1:-1;
        for(size_t j=1;j<f->n;j++){
            int rel=order(vals[j],vals[best])*d;
            if(rel>0){best=j;tie=false;}else if(!rel)tie=true;
        }
        return !tie&&actor_name(f,best,ans);
    }
    case JM_EQ:truth=order(vals[0],vals[1])==0;break;
    case JM_NE:truth=order(vals[0],vals[1])!=0;break;
    case JM_GT:truth=order(vals[0],vals[1])>0;break;
    case JM_GE:truth=order(vals[0],vals[1])>=0;break;
    case JM_LT:truth=order(vals[0],vals[1])<0;break;
    case JM_LE:truth=order(vals[0],vals[1])<=0;break;
    default:return false;
    }
    *polar=true;strcpy(ans,truth?"一致":"反証");return true;
}
bool reading_ja_quant_measure(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;if(out->n||!jq_safe(body,q))return true;
    JmRequest r={0};
    if(!parse_request(q,&r)||!collect(body,&r.facts))return true;
    char value[128];bool p=false;if(!compute_request(&r,value,&p))return true;
    JqSpan proof={0};for(size_t j=0;j<r.facts.n;j++)proof=jq_proof_union(proof,r.facts.v[j].source);
    return jq_evidence(out,value,proof,"提示資料（日本語の数量・属性・比較・集約）","reading-ja-measure-v1",polar,p);
}

/* 明示演算を認識する。一般の「何」は既存読解経路の所有に残す。 */
bool reading_ja_quant_measure_scope(const char*q){
    if(!q||!jq_japanese(q)||strlen(q)>CHAT_QUERY_MAX)return false;
    JmRequest r={0};if(!parse_request(q,&r))return false;
    if(r.op==JM_LOOKUP)return r.unit&&*r.unit;
    if(r.op==JM_EQ&&r.has_literal)return r.literal.unit&&*r.literal.unit;
    return true;
}
