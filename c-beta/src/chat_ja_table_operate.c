/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_table.h"
#include <float.h>

typedef enum {OP_SUM,OP_AVG,OP_MED,OP_MIN,OP_MAX,OP_RANGE,OP_COUNT,OP_MISS,OP_DISTINCT,OP_DUP,OP_LIST,OP_UNIQUE,OP_STD,OP_VARIANCE,OP_TRUE,OP_FALSE,OP_MODE,OP_COMPLETE} Op;
typedef struct {long double v;size_t row;} Point;
static bool pre(JqSpan*s,const char*x){if(!jq_starts(*s,x))return false;s->a+=strlen(x);*s=jq_trim(*s);return true;}
static bool same(long double a,long double b){return fabsl(a-b)<=8*LDBL_EPSILON*fmaxl(1.0L,fmaxl(fabsl(a),fabsl(b)));}
static int ascending(const void*a,const void*b){long double x=((const Point*)a)->v,y=((const Point*)b)->v;return x<y?-1:x>y?1:0;}
static bool count_out(ChatBuf*b,size_t n,const char*u){return cb_fmt(b,"%zu%s",n,u);}
static bool num_out(ChatBuf*b,long double n,const char*u){char s[128];return jq_format(n,u,s)&&cb_add(b,s);}
static bool item(ChatBuf*b,const char*s,size_t i){return (!i||cb_add(b,"、"))&&cb_add(b,s);}
static const char*value(const JtbTable*t,size_t r,size_t c){return t->r[r].v[c].s;}
static bool cell_output(const JtbCol*c,const char*v,const char*want,ChatBuf*b){
    if(jtb_missing(v))return false;
    if(!want)return cb_add(b,v);
    long double n;return jtb_numeric(c,v,want,&n)&&num_out(b,n,want);
}
static bool parse_op(const JtbTable*t,JqSpan s,int*col,Op*op){
    static const struct{const char*s;Op o;} kinds[]={
        {"の合計",OP_SUM},{"の総和",OP_SUM},{"の平均値",OP_AVG},{"の平均",OP_AVG},{"の中央値",OP_MED},{"の最小値",OP_MIN},{"の最大値",OP_MAX},{"の範囲",OP_RANGE},{"の件数",OP_COUNT},{"の有効件数",OP_COUNT},{"の欠損数",OP_MISS},{"の空欄数",OP_MISS},{"の種類数",OP_DISTINCT},{"の異なる値の数",OP_DISTINCT},{"の重複数",OP_DUP},{"の値一覧",OP_LIST},{"の値の一覧",OP_LIST},{"の一意な値",OP_UNIQUE},{"の標準偏差",OP_STD},{"の分散",OP_VARIANCE},{"の真の件数",OP_TRUE},{"の偽の件数",OP_FALSE},{"の最頻値",OP_MODE},{"の完備率",OP_COMPLETE},{"の入力率",OP_COMPLETE}};
    for(size_t i=0;i<sizeof kinds/sizeof *kinds;i++){
        JqSpan a=s;if(jq_cut_suffix(&a,kinds[i].s)&&(*col=jtb_col(t,a))>=0){*op=kinds[i].o;return true;}
    }
    return false;
}
static bool points(const JtbTable*t,size_t c,const size_t*r,size_t n,bool skip,const char*want,Point p[JTB_ROWS],size_t*m,const char**unit){
    *m=0;*unit=t->c[c].unit;
    if(want&&*want)*unit=want;
    for(size_t i=0;i<n;i++){
        const char*s=value(t,r[i],c);if(jtb_missing(s)){if(skip)continue;return false;}
        JqMeasure v;if(!jtb_measure(t->c+c,s,&v))return false;if(!*unit)*unit=v.unit;
        long double x;if(!jq_convert(&v,*unit,&x))return false;p[(*m)++]=(Point){x,r[i]};
    }
    return *m>0;
}
static bool aggregate(const JtbTable*t,size_t c,Op op,const size_t*r,size_t n,bool skip,const char*want,ChatBuf*b){
    if(op>=OP_COUNT&&op<=OP_UNIQUE){
        size_t m=0,miss=0,dup=0;const char*seen[JTB_ROWS];
        for(size_t i=0;i<n;i++){
            const char*s=value(t,r[i],c);if(jtb_missing(s)){miss++;if(op==OP_LIST&&!skip)return false;continue;}
            size_t j=0;while(j<m&&strcmp(seen[j],s))j++;if(j==m)seen[m++]=s;else dup++;
            if(op==OP_LIST&&!item(b,s,i-miss))return false;
        }
        if(op==OP_COUNT)return count_out(b,n-miss,"件");
        if(op==OP_MISS)return count_out(b,miss,"件");
        if(op==OP_DISTINCT||op==OP_DUP||op==OP_UNIQUE){
            if(miss&&!skip)return false;
            if(op==OP_DISTINCT)return count_out(b,m,"種類");
            if(op==OP_DUP)return count_out(b,dup,"件");
            for(size_t i=0;i<m;i++)if(!item(b,seen[i],i))return false;
            return m>0;
        }
        return b->n>0;
    }
    if(op==OP_TRUE||op==OP_FALSE||op==OP_COMPLETE){
        size_t m=0;for(size_t i=0;i<n;i++){
            const char*s=value(t,r[i],c);if(jtb_missing(s)){if(op!=OP_COMPLETE&&!skip)return false;continue;}
            if(op==OP_COMPLETE)m++;else{int z=jtb_bool(s);if(z<0)return false;if(z==(op==OP_TRUE))m++;}
        }
        if(op==OP_COMPLETE){char out[128];return jq_ratio(m,n,100,"%",out)&&cb_add(b,out);}
        return count_out(b,m,"件");
    }
    if(op==OP_MODE){
        size_t groups=0,counts[JTB_ROWS]={0},best=0,pick=0;const char*keys[JTB_ROWS];
        for(size_t i=0;i<n;i++){
            const char*s=value(t,r[i],c);if(jtb_missing(s)){if(!skip)return false;continue;}
            size_t j=0;while(j<groups&&strcmp(keys[j],s))j++;if(j==groups)keys[groups++]=s;counts[j]++;
        }
        for(size_t i=0;i<groups;i++)if(counts[i]>best){best=counts[i];pick=i;}
        if(!best)return false;
        for(size_t i=0;i<groups;i++)if(i!=pick&&counts[i]==best)return false;
        return cb_add(b,keys[pick]);
    }
    Point p[JTB_ROWS];size_t m;const char*u;
    if(!points(t,c,r,n,skip,want,p,&m,&u))return false;
    qsort(p,m,sizeof *p,ascending);long double sum=0,z=0;
    for(size_t i=0;i<m;i++)sum+=p[i].v;
    switch(op){
        case OP_SUM:if(!strcmp(u,"℃"))return false;z=sum;break;
        case OP_AVG:z=sum/m;break;
        case OP_MED:z=m%2?p[m/2].v:(p[m/2-1].v+p[m/2].v)/2;break;
        case OP_MIN:z=p[0].v;break;
        case OP_MAX:z=p[m-1].v;break;
        case OP_RANGE:z=p[m-1].v-p[0].v;break;
        case OP_STD:case OP_VARIANCE:for(size_t i=0;i<m;i++){long double d=p[i].v-sum/m;z+=d*d/m;}if(op==OP_STD)z=sqrtl(z);else if(*u){if(!num_out(b,z,u))return false;return cb_add(b,"²");}break;
        default:return false;
    }
    return num_out(b,z,u);
}
static bool split_question(JqSpan*s,const char**want){
    *want=NULL;const char*p=NULL,*next;JqSpan scan=*s;while((next=jq_find(scan,"は"))!=NULL){p=next;scan.a=next+3;}if(!p)return true;
    JqSpan tail=jq_trim((JqSpan){p+3,s->z});
    if(jq_starts(tail,"何")){tail.a+=3;const char*u=jq_unit(tail);if(u)*want=u;else if(!jq_is(tail,"件")&&!jq_is(tail,"行")&&!jq_is(tail,"列")&&!jq_is(tail,"種類")&&!jq_is(tail,"位")&&jq_len(tail))return false;}
    else if(!jq_is(tail,"いくつ")&&!jq_is(tail,"どれ")&&!jq_is(tail,"どの値")&&!jq_is(tail,"誰")&&!jq_is(tail,"どこ")&&!jq_is(tail,"いくら")&&!jq_is(tail,"どうなる")&&!jq_is(tail,"何")&&!jq_is(tail,"すべて")&&!jq_is(tail,"")&&!jq_is(tail,"どのような値"))return false;
    s->z=p;*s=jq_trim(*s);return true;
}
static bool group(const JtbTable*t,JqSpan s,const size_t*r,size_t n,bool skip,const char*want,ChatBuf*b){
    JqSpan a,z;if(!jq_split(s,"別の",&a,&z)&&!jq_split(s,"ごとの",&a,&z))return false;
    int key=jtb_col(t,a),c;Op op;if(key<0||!parse_op(t,z,&c,&op))return false;
    const char*keys[JTB_ROWS];size_t g=0;
    for(size_t i=0;i<n;i++){
        const char*val=value(t,r[i],(size_t)key);if(jtb_missing(val))return false;
        size_t k=0;while(k<g&&strcmp(keys[k],val))k++;if(k==g)keys[g++]=val;
    }
    for(size_t k=0;k<g;k++){
        size_t sub[JTB_ROWS],m=0;for(size_t i=0;i<n;i++)if(!strcmp(value(t,r[i],(size_t)key),keys[k]))sub[m++]=r[i];
        if(!item(b,keys[k],k)||!cb_add(b,"：")||!aggregate(t,(size_t)c,op,sub,m,skip,want,b))return false;
    }
    return g>0;
}
static bool ratio_op(const JtbTable*t,JqSpan s,const size_t*r,size_t n,bool skip,ChatBuf*b){
    JqSpan a,z;if(!jq_cut_suffix(&s,"の割合")&&!jq_cut_suffix(&s,"の比率"))return false;
    if(jq_cut_suffix(&s,"の行")){
        JtbFilter f;if(!jtb_filter(t,s,&f))return false;
        size_t count=0;for(size_t i=0;i<n;i++){JtbTruth k=jtb_match(t,r[i],&f);if(k==JTB_UNKNOWN)return false;if(k==JTB_TRUE)count++;}
        char out[128];return jq_ratio(count,n,100,"%",out)&&cb_add(b,out);
    }
    if(!jq_split(s,"に対する",&a,&z))return false;
    (void)jq_cut_suffix(&a,"の合計");(void)jq_cut_suffix(&z,"の合計");
    int den=jtb_col(t,a),num=jtb_col(t,z);if(den<0||num<0)return false;
    Point p[JTB_ROWS],q[JTB_ROWS];size_t pn,qn;const char*u,*v;
    if(!points(t,(size_t)den,r,n,skip,NULL,p,&pn,&u)||!points(t,(size_t)num,r,n,skip,u,q,&qn,&v)||pn!=qn)return false;
    long double x=0,y=0;for(size_t i=0;i<pn;i++){if(p[i].row!=q[i].row)return false;x+=p[i].v;y+=q[i].v;}
    char out[128];return jq_ratio(y,x,100,"%",out)&&cb_add(b,out);
}
static bool conflict(const JtbTable*t,JqSpan s,const size_t*r,size_t n,ChatBuf*b){
    JqSpan a,z;if(!jq_split(s,"ごとの",&a,&z)||!jq_cut_suffix(&z,"の矛盾件数"))return false;
    int k=jtb_col(t,a),c=jtb_col(t,z);if(k<0||c<0||k==c)return false;
    size_t count=0;
    for(size_t i=0;i<n;i++)if(jtb_missing(value(t,r[i],(size_t)k))||jtb_missing(value(t,r[i],(size_t)c)))return false;
    for(size_t i=0;i<n;i++){
        const char*x=value(t,r[i],(size_t)k),*v=value(t,r[i],(size_t)c);
        bool first=true;for(size_t j=0;j<i;j++)if(!strcmp(x,value(t,r[j],(size_t)k)))first=false;
        if(!first)continue;
        for(size_t j=i+1;j<n;j++)if(!strcmp(x,value(t,r[j],(size_t)k))){
            const char*w=value(t,r[j],(size_t)c);if(jtb_missing(w))return false;
            bool equal=!strcmp(v,w);JqMeasure m1,m2;if(jtb_measure(t->c+c,v,&m1)&&jtb_measure(t->c+c,w,&m2)&&(t->c[c].unit||*m1.unit||*m2.unit))equal=jq_same_measure(&m1,&m2);
            if(!equal){count++;break;}
        }
    }
    return count_out(b,count,"件");
}
static bool rank(const JtbTable*t,JqSpan s,const size_t*r,size_t n,bool skip,ChatBuf*b){
    JqSpan a,z;bool descending=true;long double limit=1;bool top=false;
    if(jq_split(s,"が最大の行の",&a,&z)){}
    else if(jq_split(s,"が最小の行の",&a,&z))descending=false;
    else if(jq_split(s,"の上位",&a,&z)||jq_split(s,"の下位",&a,&z)){
        descending=jq_find(s,"の上位")!=NULL;JqSpan tail;if(!jq_number(z,&limit,&tail)||floorl(limit)!=limit||limit<1||limit>JTB_ROWS||!pre(&tail,"件の"))return false;z=tail;top=true;
    }else return false;
    int col=jtb_col(t,a),show=jtb_col(t,z);if(col<0||show<0)return false;
    Point p[JTB_ROWS];size_t m;const char*u;if(!points(t,(size_t)col,r,n,skip,NULL,p,&m,&u)||limit>m)return false;
    qsort(p,m,sizeof *p,ascending);size_t k=(size_t)limit;
    if(k<m&&same(p[descending?m-k:k].v,p[descending?m-k-1:k-1].v))return false;
    /* Ranking order is undefined for tied rows unless all ties are explicitly
       requested; even internal ties are not arbitrarily sorted. */
    for(size_t i=0;i<k;i++){
        size_t idx=descending?m-1-i:i;if(i&&same(p[idx].v,p[descending?idx+1:idx-1].v))return false;
        const char*x=value(t,p[idx].row,(size_t)show);if(jtb_missing(x)||!item(b,x,i))return false;
    }
    (void)top;return true;
}
static bool ordinal(const JtbTable*t,JqSpan s,const size_t*r,size_t n,const char*want,ChatBuf*b){
    if(!pre(&s,"第"))return false;
    long double x;JqSpan rest;if(!jq_number(s,&x,&rest)||floorl(x)!=x||x<1||x>n||!pre(&rest,"データ行の"))return false;
    int c=jtb_col(t,rest);if(c<0)return false;
    const char*v=value(t,r[(size_t)x-1],(size_t)c);return cell_output(t->c+c,v,want,b);
}
static bool leaps(long long y){return y%4==0&&(y%100!=0||y%400==0);}
static bool decimal_date(const char**p,int*out,size_t limit){
    int v=0;size_t n=0;while(**p>='0'&&**p<='9'){if(n==limit)return false;v=v*10+*(*p)++-'0';n++;}
    if(!n)return false;
    *out=v;return true;
}
static bool date_sep(const char**p,const char*sep){size_t n=strlen(sep);if(strncmp(*p,sep,n))return false;*p+=n;return true;}
static bool period(const char*s,long double*out,int*precision){
    int y=0,m=0,d=0;const char*p=s;bool japanese=false;
    if(!decimal_date(&p,&y,4))return false;
    if(date_sep(&p,"年"))japanese=true;else if(!date_sep(&p,"-"))return false;
    if(!decimal_date(&p,&m,2))return false;
    if(japanese&&!date_sep(&p,"月"))return false;
    if(*p){if(!japanese&&!date_sep(&p,"-"))return false;if(!decimal_date(&p,&d,2)||d==0)return false;if(japanese&&!date_sep(&p,"日"))return false;}
    if(*p)return false;
    static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(y<1||y>9999||m<1||m>12||d<0||d>days[m-1]+(m==2&&leaps(y)))return false;
    *out=(long double)((y*12+m)*32+d);*precision=d?3:2;return true;
}
static bool timeseries(const JtbTable*t,JqSpan s,const size_t*r,size_t n,ChatBuf*b){
    JqSpan a,z;if(!jq_split(s,"順の",&a,&z))return false;
    enum{DIFF,RATE,TREND,NET,NET_RATE}op;
    if(jq_cut_suffix(&z,"の前期差"))op=DIFF;else if(jq_cut_suffix(&z,"の前期増減率"))op=RATE;else if(jq_cut_suffix(&z,"の推移"))op=TREND;else if(jq_cut_suffix(&z,"の初回から最終回の増減"))op=NET;else if(jq_cut_suffix(&z,"の初回から最終回の増減率"))op=NET_RATE;else return false;
    int date=jtb_col(t,a),col=jtb_col(t,z);if(date<0||col<0||n<(op==TREND?1:2))return false;
    Point p[JTB_ROWS];size_t m;const char*u;if(!points(t,(size_t)col,r,n,false,NULL,p,&m,&u))return false;
    Point order[JTB_ROWS];bool isdate=false,isnum=false;int date_precision=0;const char*du=NULL;
    for(size_t i=0;i<n;i++){
        const char*x=value(t,r[i],(size_t)date);long double z0;if(jtb_missing(x))return false;
        int precision=0;if(period(x,&z0,&precision)){if(date_precision&&date_precision!=precision)return false;date_precision=precision;isdate=true;}else{JqMeasure v;if(!jtb_measure(t->c+date,x,&v))return false;if(!du)du=v.unit;if(!jq_convert(&v,du,&z0))return false;isnum=true;}
        if(isdate&&isnum)return false;
        order[i]=(Point){z0,i};
    }
    qsort(order,n,sizeof *order,ascending);
    for(size_t i=1;i<n;i++)if(same(order[i].v,order[i-1].v))return false;
    long double first=p[order[0].row].v,last=p[order[n-1].row].v;
    if(op==NET)return num_out(b,last-first,u);
    if(op==NET_RATE)return first!=0&&num_out(b,(last-first)/first*100,"%");
    for(size_t i=op==TREND?0:1;i<n;i++){
        size_t j=order[i].row;const char*x=value(t,r[j],(size_t)date);if(!item(b,x,i-(op==TREND?0:1))||!cb_add(b,"："))return false;
        long double now=p[j].v;if(op==TREND){if(!num_out(b,now,u))return false;continue;}
        long double prev=p[order[i-1].row].v;if(op==RATE){if(!prev||!num_out(b,(now-prev)/prev*100,"%"))return false;}else if(!num_out(b,now-prev,u))return false;
    }
    return true;
}
static bool op_main(const JtbTable*t,JqSpan s,ChatBuf*b){
    /* A question about conditional row proportions must preserve condition
       scope instead of prematurely selecting its numerator rows. */
    bool skip=pre(&s,"欠損を除いて");const char*want;
    if(!split_question(&s,&want))return false;
    size_t r[JTB_ROWS],n=0;
    bool special=jq_ends(s,"の行の割合")||jq_ends(s,"の行の比率")||jq_find(s,"が最大の行の")||jq_find(s,"が最小の行の");
    if(special){for(size_t i=0;i<t->nr;i++)r[n++]=i;}else if(!jtb_selection(t,&s,r,&n))return false;
    if(jq_is(s,"行数")||jq_is(s,"件数")||jq_is(s,"データ行数"))return count_out(b,n,"行");
    if(jq_is(s,"列数"))return count_out(b,t->nc,"列");
    if(jq_is(s,"列名")||jq_is(s,"列名一覧")){for(size_t i=0;i<t->nc;i++)if(!item(b,t->c[i].name,i))return false;return true;}
    int c=jtb_col(t,s);if(c>=0&&n==1){const char*v=value(t,r[0],(size_t)c);return cell_output(t->c+c,v,want,b);}
    Op op;if(parse_op(t,s,&c,&op))return aggregate(t,(size_t)c,op,r,n,skip,want,b);
    if(jq_find(s,"の矛盾件数"))return conflict(t,s,r,n,b);
    if(jq_find(s,"別の")||jq_find(s,"ごとの"))return group(t,s,r,n,skip,want,b);
    if(jq_ends(s,"の割合")||jq_ends(s,"の比率"))return ratio_op(t,s,r,n,skip,b);
    if(jq_find(s,"が最大の行の")||jq_find(s,"が最小の行の")||jq_find(s,"の上位")||jq_find(s,"の下位"))return rank(t,s,r,n,skip,b);
    if(jq_starts(s,"第"))return ordinal(t,s,r,n,want,b);
    if(jq_find(s,"順の"))return timeseries(t,s,r,n,b);
    return false;
}
bool jtb_operate(const JtbTable*t,JqSpan s,ChatBuf*b){
    if(!op_main(t,s,b)||b->failed||!b->n||b->n>JTB_ANSWER)return false;
    return true;
}
