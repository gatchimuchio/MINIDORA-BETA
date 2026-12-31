/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_quant.h"

/* 時刻・暦日・順序の型は独立。日付のない時刻差に翌日を仮定しない。 */
typedef enum {JT_CLOCK,JT_DATE,JT_DATETIME} JtKind;
typedef struct {JtKind kind;int64_t value;} JtTime;
typedef struct {char key[JQ_COORD_MAX];JtTime val;JqSpan proof;bool found,blocked;} JtObserved;
typedef enum {JT_DELTA,JT_BEFORE,JT_AFTER,JT_WHEN,JT_WEEKDAY,JT_EARLIER,JT_LATER,JT_DURATION,JT_SEQUENCE_INDEX,JT_SEQUENCE_NEXT,JT_SEQUENCE_PREV,JT_SEQUENCE_FIRST,JT_SEQUENCE_LAST,JT_SEQUENCE_COUNT,JT_SEQUENCE_POSITION} JtOp;
typedef struct {JtOp op;JtObserved a,b;const char*unit;JqSpan target;size_t index;int requested_time_kind;bool explicit_order;} JtRequest;
static bool jt_int(JqSpan s,int *out,JqSpan*rest){
    long double x;if(!jq_number(s,&x,rest)||x<0||x>9999||floorl(x)!=x)return false;
    *out=(int)x;return true;
}
static bool jt_marker(JqSpan*s,const char*marker){if(!jq_starts(*s,marker))return false;s->a+=strlen(marker);*s=jq_trim(*s);return true;}
static bool jt_leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
static int jt_month_days(int y,int m){static const int n[]={31,28,31,30,31,30,31,31,30,31,30,31};return n[m-1]+(m==2&&jt_leap(y));}
static bool jt_date(JqSpan s,int64_t*out,JqSpan*rest){
    int y,m,d;JqSpan r;
    if(!jt_int(s,&y,&r)||y<1)return false;
    bool ja=jt_marker(&r,"年");if(!ja&&!jt_marker(&r,"-")&&!jt_marker(&r,"/"))return false;
    const char*sep=ja?"月":(jq_find(r,"-")?"-":"/");
    if(!jt_int(r,&m,&r)||!jt_marker(&r,sep)||!jt_int(r,&d,&r)||(ja&&!jt_marker(&r,"日")))return false;
    if(m<1||m>12||d<1||d>jt_month_days(y,m))return false;
    int64_t days=(int64_t)(y-1)*365+(y-1)/4-(y-1)/100+(y-1)/400;
    for(int j=1;j<m;j++)days+=jt_month_days(y,j);
    *out=days+d-1;*rest=r;return true;
}
static bool jt_clock(JqSpan s,int64_t*out){
    int h,m=0,sec=0;JqSpan r=s;int ampm=0;
    if(jq_is(s,"正午")){*out=12*3600;return true;}
    if(jt_marker(&r,"午前"))ampm=1;else if(jt_marker(&r,"午後"))ampm=2;
    if(!jt_int(r,&h,&r))return false;
    if(jt_marker(&r,"時")){
        if(jt_marker(&r,"半"))m=30;
        else if(jq_len(r)){
            if(!jt_int(r,&m,&r)||!jt_marker(&r,"分"))return false;
            if(jq_len(r)&&(!jt_int(r,&sec,&r)||!jt_marker(&r,"秒")))return false;
        }
    }else if(jt_marker(&r,":")||jt_marker(&r,"：")){
        if(!jt_int(r,&m,&r))return false;
        if(jt_marker(&r,":")||jt_marker(&r,"："))if(!jt_int(r,&sec,&r))return false;
    }else return false;
    if(jq_len(r)||m>59||sec>59||h>23)return false;
    if(ampm){if(h<1||h>12)return false;h=h%12+(ampm==2?12:0);}
    *out=h*3600+m*60+sec;return true;
}
static bool jt_value(JqSpan s,JtTime*out){
    JqSpan r;int64_t days,sec;
    if(jt_date(s,&days,&r)){
        if(!jq_len(r)){*out=(JtTime){JT_DATE,days};return true;}
        (void)jt_marker(&r,"T");if(!jt_clock(r,&sec))return false;
        *out=(JtTime){JT_DATETIME,days*86400+sec};return true;
    }
    if(!jt_clock(s,&sec))return false;
    *out=(JtTime){JT_CLOCK,sec};return true;
}
static bool jt_key(JqSpan s,char key[JQ_COORD_MAX]){return jq_coord(s)&&jq_copy(s,key,JQ_COORD_MAX);}
static bool jt_source(JqSpan s,char key[JQ_COORD_MAX],JqSpan*val){
    JqSpan lhs,rhs,a,b;
    if(!jq_split(s,"は",&lhs,&rhs))return false;
    if(jq_split(rhs,"に",&a,&b)){
        static const struct {const char*event,*coord;} ev[]={
            {"開始した","開始時刻"},{"始まった","開始時刻"},{"始まる","開始時刻"},{"出発した","出発時刻"},{"到着した","到着時刻"},
            {"終了した","終了時刻"},{"終わった","終了時刻"},{"閉店した","閉店時刻"},{"開店した","開店時刻"},
            {"開催された","開催日"},{"生まれた","生年月日"},{"死亡した","死亡日"},{"完成した","完成日"},{"発生した","発生日"}
        };
        for(size_t j=0;j<sizeof ev/sizeof*ev;j++)if(jq_is(b,ev[j].event)){
            if(!jq_join_key(lhs,jq_span(ev[j].coord),key))return false;
            *val=a;return true;
        }
        return false;
    }
    if(!jt_key(lhs,key))return false;
    *val=jq_assertion(rhs);return true;
}
static bool jt_order_word(JqSpan*s,int*dir);
static void jt_observe(JtObserved*x,const char*key,JqSpan val,JqClause c){
    if(!x->key[0]||strcmp(x->key,key))return;
    JqSpan edge=val;int dir;if(jt_order_word(&edge,&dir))return;
    JtTime t;
    if(jq_risky(c.text)||!jt_value(val,&t)){x->blocked=true;return;}
    if(x->found&&(x->val.kind!=t.kind||x->val.value!=t.value))x->blocked=true;
    else{x->found=true;x->val=t;x->proof=c.proof;}
}
static bool jt_collect(const char*b,JtRequest*r){
    JqScan s={b,NULL,0,false};JqClause c;
    while(jq_next(&s,&c)){
        char key[JQ_COORD_MAX];JqSpan val;
        if(!jt_source(c.text,key,&val))continue;
        jt_observe(&r->a,key,val,c);
        jt_observe(&r->b,key,val,c);
    }
    return !s.invalid;
}
static bool jt_query_unit(JqSpan s,const char**unit){
    if(jq_is(s,"どれくらい")||jq_is(s,"どのくらい")||jq_is(s,"いくつ")||jq_is(s,"何")){*unit=NULL;return true;}
    if(!jt_marker(&s,"何"))return false;
    const char*u=jq_unit(s);
    if(!u||(strcmp(u,"日")&&strcmp(u,"週間")&&strcmp(u,"時間")&&strcmp(u,"分")&&strcmp(u,"秒")))return false;
    *unit=u;return true;
}
static bool jt_both(JtRequest*r,JqSpan a,JqSpan b){return !jq_eq(a,b)&&jt_key(a,r->a.key)&&jt_key(b,r->b.key);}
static bool jt_order_word(JqSpan*s,int*dir){
    if(jq_cut_suffix(s,"より前")||jq_cut_suffix(s,"より先")||jq_cut_suffix(s,"の前")||jq_cut_suffix(s,"より早い")){*dir=-1;return true;}
    if(jq_cut_suffix(s,"より後")||jq_cut_suffix(s,"の後")||jq_cut_suffix(s,"より遅い")){*dir=1;return true;}
    return false;
}
static bool jt_parse(const char*q,JtRequest*r){
    JqSpan s=jq_question(q),lhs,rhs,a,b;
    if(!jq_split(s,"は",&lhs,&rhs))return false;
    if(jq_is(rhs,"何曜日")){r->op=JT_WEEKDAY;return jt_key(lhs,r->a.key);}
    JqSpan duration=lhs;
    if(jq_cut_suffix(&duration,"までの時間")||jq_cut_suffix(&duration,"までの期間")||jq_cut_suffix(&duration,"まで")){
        r->op=JT_DURATION;return jq_split(duration,"から",&a,&b)&&jt_both(r,a,b)&&jt_query_unit(rhs,&r->unit);
    }
    duration=lhs;
    if(jq_cut_suffix(&duration,"の時間差")||jq_cut_suffix(&duration,"の日数差")||jq_cut_suffix(&duration,"の経過時間")||jq_cut_suffix(&duration,"の差")){
        /* 「差」の型は二つの実際の時刻・暦日が観測できた場合だけ。 */
        r->op=JT_DELTA;return jq_split(duration,"と",&a,&b)&&jt_both(r,a,b)&&jt_query_unit(rhs,&r->unit);
    }
    if(jq_is(rhs,"何時")||jq_is(rhs,"何時何分")||jq_is(rhs,"何日")||jq_is(rhs,"いつ")){
        r->op=JT_WHEN;
        r->requested_time_kind=jq_is(rhs,"何日")?1:(jq_is(rhs,"何時")||jq_is(rhs,"何時何分"))?2:0;
        return jt_key(lhs,r->a.key);
    }
    if(jq_is(rhs,"どちらが先")||jq_is(rhs,"どちらが前")||jq_is(rhs,"どちらが早い")||
       jq_is(rhs,"どちらが後")||jq_is(rhs,"どちらが遅い")){
        r->op=(jq_ends(rhs,"後")||jq_ends(rhs,"遅い"))?JT_LATER:JT_EARLIER;
        (void)jq_cut_suffix(&lhs,"で");
        r->explicit_order=true;return jq_split(lhs,"と",&a,&b)&&jt_both(r,a,b);
    }
    int dir;JqSpan target=rhs;
    if(jt_order_word(&target,&dir)){
        r->op=dir<0?JT_BEFORE:JT_AFTER;r->explicit_order=true;return jt_both(r,lhs,target);
    }
    /* 名前付き順序列。文書で明示した列のみ対象。 */
    if(jq_cut_suffix(&lhs,"の最初")||jq_cut_suffix(&lhs,"の先頭")){r->op=JT_SEQUENCE_FIRST;return (jq_is(rhs,"何")||jq_is(rhs,"誰")||jq_is(rhs,"どれ"))&&jt_key(lhs,r->a.key);}
    if(jq_cut_suffix(&lhs,"の最後")||jq_cut_suffix(&lhs,"の末尾")){r->op=JT_SEQUENCE_LAST;return (jq_is(rhs,"何")||jq_is(rhs,"誰")||jq_is(rhs,"どれ"))&&jt_key(lhs,r->a.key);}
    if(jq_cut_suffix(&lhs,"の項目数")||jq_cut_suffix(&lhs,"の手順数")){
        r->op=JT_SEQUENCE_COUNT;return jq_is(rhs,"いくつ")||jq_is(rhs,"何")||jq_is(rhs,"何個")||jq_is(rhs,"何手順")?jt_key(lhs,r->a.key):false;
    }
    if(jq_split(lhs,"の第",&a,&b)||jq_split(lhs,"の",&a,&b)){
        if(jq_cut_suffix(&b,"番目")||jq_cut_suffix(&b,"番")||jq_cut_suffix(&b,"項")){
            int n;JqSpan end;if(!jt_int(b,&n,&end)||jq_len(end)||n<1)return false;
            r->op=JT_SEQUENCE_INDEX;r->index=(size_t)n-1;return jt_key(a,r->a.key)&&(jq_is(rhs,"何")||jq_is(rhs,"誰")||jq_is(rhs,"どれ"));
        }
    }
    if(jq_split(lhs,"で",&a,&b)){
        if(jq_cut_suffix(&b,"の次")||jq_cut_suffix(&b,"の直後"))r->op=JT_SEQUENCE_NEXT;
        else if(jq_cut_suffix(&b,"の前")||jq_cut_suffix(&b,"の直前"))r->op=JT_SEQUENCE_PREV;
        else if(jq_is(rhs,"何番目"))r->op=JT_SEQUENCE_POSITION;
        else return false;
        if(r->op!=JT_SEQUENCE_POSITION&&!jq_is(rhs,"何")&&!jq_is(rhs,"誰")&&!jq_is(rhs,"どれ"))return false;
        r->target=b;return jt_key(a,r->a.key)&&jq_coord(b);
    }
    return false;
}
static bool jt_day_print(int64_t day,char out[128],int64_t sec,bool time){
    int y=1,m=1;int64_t hi=9999;
    if(day<0||day>3652058)return false;
    /* Gregorian day number to date by bounded binary search. */
    while(y<hi){int k=(y+(int)hi+1)/2;int64_t first=(int64_t)(k-1)*365+(k-1)/4-(k-1)/100+(k-1)/400;
        if(first<=day)y=k;else hi=k-1;}
    day-=(int64_t)(y-1)*365+(y-1)/4-(y-1)/100+(y-1)/400;
    while(m<12&&day>=jt_month_days(y,m)){day-=jt_month_days(y,m);m++;}
    int n=time?snprintf(out,128,"%d年%d月%lld日%lld時%lld分%lld秒",y,m,(long long)day+1,(long long)(sec/3600),(long long)((sec/60)%60),(long long)(sec%60)):
      snprintf(out,128,"%d年%d月%lld日",y,m,(long long)day+1);
    return n>0&&n<128;
}
static bool jt_print(JtTime x,char out[128]){
    if(x.kind==JT_DATE)return jt_day_print(x.value,out,0,false);
    if(x.kind==JT_DATETIME)return jt_day_print(x.value/86400,out,x.value%86400,true);
    int n=snprintf(out,128,"%lld時%lld分%lld秒",(long long)(x.value/3600),(long long)(x.value/60%60),(long long)(x.value%60));
    return n>0&&n<128;
}

/* 明示された前後関係のみの有向グラフ。閉路がある資料は棄権。
   名称同一性は原文の照合。前後関係から日数・時刻を生成しない。 */
#define JT_NODES 64
typedef struct {JqSpan names[JT_NODES];size_t n;bool edges[JT_NODES][JT_NODES];JqSpan proofs[JT_NODES][JT_NODES];bool invalid;} JtGraph;
static size_t jt_node(JtGraph*g,JqSpan name){
    if(!jq_coord(name)){g->invalid=true;return JT_NODES;}
    for(size_t j=0;j<g->n;j++)if(jq_eq(g->names[j],name))return j;
    if(g->n==JT_NODES){g->invalid=true;return JT_NODES;}
    g->names[g->n]=name;return g->n++;
}
static void jt_pair_add(JtGraph*g,JqSpan a,JqSpan b,JqSpan source){
    size_t x=jt_node(g,a),y=jt_node(g,b);if(x==JT_NODES||y==JT_NODES)return;
    g->edges[x][y]=true;g->proofs[x][y]=source;
}
static bool jt_graph_observe(const char*body,JtRequest*r,int*out,JqSpan*proof,bool*invalid){
    JtGraph g={0};size_t a=jt_node(&g,jq_span(r->a.key)),b=jt_node(&g,jq_span(r->b.key));
    JqScan sc={body,NULL,0,false};JqClause c;
    while(jq_next(&sc,&c)){
        if(jq_risky(c.text))continue;
        JqSpan lhs,rhs;int dir;
        if(jq_split(c.text,"は",&lhs,&rhs)){
            rhs=jq_assertion(rhs);
            if(jt_order_word(&rhs,&dir)){
                if(dir<0)jt_pair_add(&g,lhs,rhs,c.proof);else jt_pair_add(&g,rhs,lhs,c.proof);
            }
        }
    }
    *invalid=sc.invalid||g.invalid;if(*invalid)return false;
    for(size_t k=0;k<g.n;k++)for(size_t i=0;i<g.n;i++)if(g.edges[i][k])for(size_t j=0;j<g.n;j++)if(g.edges[k][j]&&!g.edges[i][j]){
        g.edges[i][j]=true;g.proofs[i][j]=jq_proof_union(g.proofs[i][k],g.proofs[k][j]);
    }
    for(size_t k=0;k<g.n;k++)if(g.edges[k][k]&&(k==a||k==b||g.edges[a][k]||g.edges[k][a]||g.edges[b][k]||g.edges[k][b])){*invalid=true;return false;}
    if(g.edges[a][b]&&g.edges[b][a]){*invalid=true;return false;}
    if(g.edges[a][b]){*out=-1;*proof=g.proofs[a][b];return true;}
    if(g.edges[b][a]){*out=1;*proof=g.proofs[b][a];return true;}
    return false;
}

typedef struct {JqSpan items[JQ_COUNT_MAX],proof;size_t n;bool found,conflict;} JtSequence;
static bool jt_list(JqSpan s,JtSequence*out){
    JqSpan text=jq_assertion(s);
    if(jq_find(text,"など")||jq_find(text,"ほか")||jq_find(text,"一部")||jq_find(text,"または"))return false;
    static const char *const separators[]={"、","，",",","→","->","、次に","→次に",NULL};
    const char*p=text.a;
    while(p<text.z){
        const char*z=NULL;size_t n=0;
        for(size_t k=0;separators[k];k++){
            const char*x=jq_find((JqSpan){p,text.z},separators[k]);
            if(x&&(!z||x<z||(x==z&&strlen(separators[k])>n))){z=x;n=strlen(separators[k]);}
        }
        JqSpan item=jq_trim((JqSpan){p,z?z:text.z});
        if(!jq_coord(item)||out->n==JQ_COUNT_MAX)return false;
        /* 重複は回次・位置の同一性を不明にするため棄権。 */
        for(size_t k=0;k<out->n;k++)if(jq_eq(item,out->items[k]))return false;
        out->items[out->n++]=item;
        if(!z)break;
        p=z+n;if(p>=text.z)return false;
    }
    return out->n>0;
}
static bool jt_seq_lookup(const char*body,JtRequest*r,char answer[128],JqSpan*proof){
    JqScan scan={body,NULL,0,false};JqClause c;JtSequence seq={0};
    while(jq_next(&scan,&c)){
        JqSpan lhs,rhs;
        if(!jq_split(c.text,"は",&lhs,&rhs))continue;
        if(!(jq_cut_suffix(&lhs,"の順序")||jq_cut_suffix(&lhs,"の順番")||jq_cut_suffix(&lhs,"の手順")||jq_cut_suffix(&lhs,"の並び")))continue;
        if(!jq_is(lhs,r->a.key))continue;
        JtSequence next={0};
        if(jq_risky(c.text)||!jt_list(rhs,&next)){seq.conflict=true;continue;}
        if(seq.found){
            if(seq.n!=next.n)seq.conflict=true;
            else for(size_t j=0;j<seq.n;j++)if(!jq_eq(seq.items[j],next.items[j]))seq.conflict=true;
        }else{bool conflict=seq.conflict;seq=next;seq.found=true;seq.conflict=conflict;seq.proof=c.proof;}
    }
    if(scan.invalid||!seq.found||seq.conflict||!seq.n)return false;
    size_t i=0;
    switch(r->op){
    case JT_SEQUENCE_COUNT:{int n=snprintf(answer,128,"%zu",seq.n);*proof=seq.proof;return n>0&&n<128;}
    case JT_SEQUENCE_FIRST:i=0;break;
    case JT_SEQUENCE_LAST:i=seq.n-1;break;
    case JT_SEQUENCE_INDEX:i=r->index;break;
    default:
        for(i=0;i<seq.n;i++)if(jq_eq(seq.items[i],r->target))break;
        if(i==seq.n)return false;
        if(r->op==JT_SEQUENCE_POSITION){int n=snprintf(answer,128,"%zu番目",i+1);*proof=seq.proof;return n>0&&n<128;}
        if(r->op==JT_SEQUENCE_NEXT)i++;else if(r->op==JT_SEQUENCE_PREV){if(!i)return false;i--;}else return false;
        break;
    }
    if(i>=seq.n)return false;
    *proof=seq.proof;return jq_copy(seq.items[i],answer,128);
}
static bool jt_answer(const char*body,JtRequest*r,char answer[128],bool*polar,JqSpan*proof){
    *polar=false;
    if(r->op>=JT_SEQUENCE_INDEX)return jt_seq_lookup(body,r,answer,proof);
    if(!jt_collect(body,r)||r->a.blocked||r->b.blocked)return false;
    if(r->op==JT_WEEKDAY||r->op==JT_WHEN){
        if(!r->a.found)return false;
        *proof=r->a.proof;
        if(r->op==JT_WHEN){
            JtTime t=r->a.val;
            if(r->requested_time_kind==1){if(t.kind==JT_CLOCK)return false;if(t.kind==JT_DATETIME){t.kind=JT_DATE;t.value/=86400;}}
            if(r->requested_time_kind==2){if(t.kind==JT_DATE)return false;if(t.kind==JT_DATETIME){t.kind=JT_CLOCK;t.value%=86400;}}
            return jt_print(t,answer);
        }
        if(r->a.val.kind==JT_CLOCK)return false;
        int64_t day=r->a.val.kind==JT_DATE?r->a.val.value:r->a.val.value/86400;
        static const char*const days[]={"月曜日","火曜日","水曜日","木曜日","金曜日","土曜日","日曜日"};
        strcpy(answer,days[day%7]);return true;
    }
    bool pair=r->a.found&&r->b.found&&r->a.val.kind==r->b.val.kind;
    int64_t a=r->a.val.value,b=r->b.val.value;
    if(r->explicit_order){
        int order=0,graph=0;JqSpan graph_proof={0};bool invalid=false;
        bool graph_found=jt_graph_observe(body,r,&graph,&graph_proof,&invalid);
        if(invalid)return false;
        if(pair){order=(a>b)-(a<b);*proof=jq_proof_union(r->a.proof,r->b.proof);if(graph_found&&graph!=order)return false;}
        else if(graph_found){order=graph;*proof=graph_proof;}
        else return false;
        if(r->op==JT_EARLIER||r->op==JT_LATER){
            if(!order)return false;
            const char*key=((order<0)==(r->op==JT_EARLIER))?r->a.key:r->b.key;
            return jq_copy(jq_span(key),answer,128);
        }
        *polar=true;strcpy(answer,((r->op==JT_BEFORE&&order<0)||(r->op==JT_AFTER&&order>0))?"一致":"反証");return true;
    }
    if(!pair)return false;
    int64_t delta=b-a;
    if(r->op==JT_DURATION&&delta<0)return false;
    if(delta<0)delta=-delta;
    *proof=jq_proof_union(r->a.proof,r->b.proof);
    long double seconds=(long double)delta*(r->a.val.kind==JT_DATE?86400:1);
    const char*u=r->unit?r->unit:(r->a.val.kind==JT_DATE?"日":"秒");
    JqMeasure observed={seconds,"秒","時間",1,false,false};
    long double n;if(!jq_convert(&observed,u,&n))return false;
    return jq_format(n,u,answer);
}
bool reading_ja_quant_time(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;if(out->n||!jq_safe(body,q))return true;
    JtRequest r={0};if(!jt_parse(q,&r))return true;
    char value[128];bool p=false;JqSpan proof={0};if(!jt_answer(body,&r,value,&p,&proof))return true;
    return jq_evidence(out,value,proof,"提示資料（日本語の暦日・時刻・経過・順序）","reading-ja-time-v1",polar,p);
}

bool reading_ja_quant_time_scope(const char*q){
    if(!q||!jq_japanese(q)||strlen(q)>CHAT_QUERY_MAX)return false;
    JtRequest r={0};if(!jt_parse(q,&r))return false;
    if(r.op==JT_WHEN)return false;
    if(r.op==JT_DELTA||r.op==JT_DURATION)return r.unit!=NULL;
    if(r.op>=JT_SEQUENCE_INDEX)return true;
    return r.op==JT_WEEKDAY||r.explicit_order;
}
