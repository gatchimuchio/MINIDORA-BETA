/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_table.h"
#include <float.h>
static bool eqnum(long double x,long double y){return fabsl(x-y)<=8*LDBL_EPSILON*fmaxl(1.0L,fmaxl(fabsl(x),fabsl(y)));}
static bool add_term(const JtbTable*t,JqSpan s,JtbFilter*f,unsigned group){
    if(f->n==JTB_TERMS)return false;
    JtbTerm x={0};x.group=group;JqSpan a,b;bool found=false;
    static const struct{const char *sep;JtbCmp op;} tokens[]={{">=",JTB_GE},{"<=",JTB_LE},{"!=",JTB_NE},{"≠",JTB_NE},{"≥",JTB_GE},{"≤",JTB_LE},{"＝",JTB_EQ},{"=",JTB_EQ},{">",JTB_GT},{"<",JTB_LT},{"が",JTB_EQ}};
    for(size_t i=0;i<sizeof tokens/sizeof *tokens;i++)if(jq_split(s,tokens[i].sep,&a,&b)&&jtb_col(t,a)>=0){x.op=tokens[i].op;x.col=(size_t)jtb_col(t,a);found=true;break;}
    if(!found)return false;
    bool quoted=jq_starts(b,"「")&&jq_ends(b,"」");
    if((jq_find(b,"「")||jq_find(b,"」"))&&!quoted)return false;
    if(x.op==JTB_EQ&&!quoted){
        JqSpan r=b,lo,hi;
        if(jq_is(b,"欠損")||jq_is(b,"空欄"))x.op=JTB_MISSING;
        else if(jq_is(b,"欠損していない")||jq_is(b,"欠損以外")||jq_is(b,"入力済み"))x.op=JTB_PRESENT;
        else if(jq_cut_suffix(&r,"以下")&&jq_split(r,"以上",&lo,&hi)){x.op=JTB_RANGE;b=lo;x.b=hi;}
        else {r=b;if(jq_cut_suffix(&r,"まで")&&jq_split(r,"から",&lo,&hi)){x.op=JTB_RANGE;b=lo;x.b=hi;}
            else {static const struct{const char*s;JtbCmp op;} suf[]={{"以上",JTB_GE},{"以下",JTB_LE},{"未満",JTB_LT},{"より大きい",JTB_GT},{"より小さい",JTB_LT},{"ではない",JTB_NE},{"以外",JTB_NE}};
                for(size_t k=0;k<sizeof suf/sizeof *suf;k++){r=b;if(jq_cut_suffix(&r,suf[k].s)){b=r;x.op=suf[k].op;break;}}
            }
        }
    }
    if(!jq_len(b)||jq_len(b)>=JTB_VALUE)return false;
    if(quoted){b.a+=3;b.z-=3;if(!jq_len(b)||jq_find(b,"「")||jq_find(b,"」"))return false;}
    if(x.op==JTB_GT||x.op==JTB_GE||x.op==JTB_LT||x.op==JTB_LE||x.op==JTB_RANGE){
        char val[JTB_VALUE];JqMeasure low;if(!jq_copy(b,val,sizeof val)||!jtb_measure(t->c+x.col,val,&low))return false;
        if(x.op==JTB_RANGE){long double hi;if(!jq_copy(x.b,val,sizeof val)||!jtb_numeric(t->c+x.col,val,low.unit,&hi)||low.value>hi)return false;}
    }
    x.a=b;f->term[f->n++]=x;return true;
}
bool jtb_filter(const JtbTable*t,JqSpan s,JtbFilter*f){
    memset(f,0,sizeof *f);if(!jq_len(s))return true;unsigned group=0;
    while(jq_len(s)){
        const char*and=jq_find(s,"かつ"),*or=jq_find(s,"または"),*p=NULL;size_t n=0;bool next=false;
        if(and&&(!or||and<or)){p=and;n=strlen("かつ");}else if(or){p=or;n=strlen("または");next=true;}
        JqSpan a=jq_trim((JqSpan){s.a,p?p:s.z});if(!add_term(t,a,f,group))return false;
        if(!p)break;
        if(next)group++;
        s.a=p+n;if(!jq_len(jq_trim(s)))return false;
    }
    f->groups=group+1;return true;
}
static JtbTruth compare(const JtbTable*t,size_t i,const JtbTerm*x){
    const char*s=t->r[i].v[x->col].s;const JtbCol*c=t->c+x->col;
    bool miss=jtb_missing(s);if(x->op==JTB_PRESENT)return miss?JTB_FALSE:JTB_TRUE;if(x->op==JTB_MISSING)return miss?JTB_TRUE:JTB_FALSE;
    if(miss)return JTB_UNKNOWN;
    char v[JTB_VALUE];if(!jq_copy(x->a,v,sizeof v))return JTB_UNKNOWN;
    bool equal=false;int order=0;
    JqMeasure a,b;bool anum=jtb_measure(c,s,&a),bnum=jtb_measure(c,v,&b),num=anum&&bnum;
    if(c->unit&&!num)return JTB_UNKNOWN;
    if(!num&&((anum&&*a.unit)||(bnum&&*b.unit)))return JTB_UNKNOWN;
    if(x->op==JTB_EQ||x->op==JTB_NE){
        int aa=jtb_bool(s),bb=jtb_bool(v);
        bool logical=!strcmp(v,"真")||!strcmp(v,"偽")||!strcmp(v,"true")||!strcmp(v,"TRUE")||!strcmp(v,"false")||!strcmp(v,"FALSE");
        if(logical){if(aa<0||bb<0)return JTB_UNKNOWN;equal=aa==bb;}
        else if(num&&(c->unit||*a.unit||*b.unit)){long double y;if(!jq_convert(&b,a.unit,&y))return JTB_UNKNOWN;equal=eqnum(a.value,y);}
        else equal=!strcmp(s,v);
    }else{
        long double y;if(!num||!jq_convert(&b,a.unit,&y))return JTB_UNKNOWN;
        equal=eqnum(a.value,y);order=equal?0:a.value>y?1:-1;
        if(x->op==JTB_RANGE){char hi[JTB_VALUE];long double h;if(!jq_copy(x->b,hi,sizeof hi)||!jtb_numeric(c,hi,a.unit,&h)||y>h)return JTB_UNKNOWN;return (order>=0&&(a.value<h||eqnum(a.value,h)))?JTB_TRUE:JTB_FALSE;}
    }
    bool yes=x->op==JTB_EQ?equal:x->op==JTB_NE?!equal:x->op==JTB_GT?order>0:x->op==JTB_GE?order>=0:x->op==JTB_LT?order<0:order<=0;
    return yes?JTB_TRUE:JTB_FALSE;
}
JtbTruth jtb_match(const JtbTable*t,size_t row,const JtbFilter*f){
    if(!f->n)return JTB_TRUE;
    bool unknown=false;for(unsigned g=0;g<f->groups;g++){
        bool no=false,maybe=false;for(size_t i=0;i<f->n;i++)if(f->term[i].group==g){JtbTruth z=compare(t,row,f->term+i);if(z==JTB_FALSE)no=true;else if(z==JTB_UNKNOWN)maybe=true;}
        if(!no&&!maybe)return JTB_TRUE;
        if(!no&&maybe)unknown=true;
    }
    return unknown?JTB_UNKNOWN:JTB_FALSE;
}
bool jtb_selection(const JtbTable*t,JqSpan*s,size_t rows[JTB_ROWS],size_t*n){
    JtbFilter f={0};const char*p=jq_find(*s,"の行の");size_t cut=strlen("の行の");
    if(!p){p=jq_find(*s,"の行は");cut=strlen("の行は");}
    if(p){JqSpan a={s->a,p};if(!jtb_filter(t,a,&f))return false;s->a=p+cut;}
    *n=0;for(size_t i=0;i<t->nr;i++){JtbTruth z=jtb_match(t,i,&f);if(z==JTB_UNKNOWN)return false;if(z==JTB_TRUE)rows[(*n)++]=i;}
    return true;
}
