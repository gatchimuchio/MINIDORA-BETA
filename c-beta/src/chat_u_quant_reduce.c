/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"
static long double base(const UqFact*f){return f->value*(f->unit?f->unit->scale:1);}
bool uq_reduce(const UqQuery*q,const UqSelection*s,char value[512],bool*conflict){
 if(!s->n)return false;
 const UqFact*f=s->rows[0];long double sum=0,min=base(f),max=min;
 for(size_t i=0;i<s->n;i++){
    long double x=base(s->rows[i]);sum+=x;if(x<min)min=x;if(x>max)max=x;
 }
 long double x=0;
 switch(q->op){
 case UQ_VALUE: if(s->n!=1)return false;x=base(f);break;
 case UQ_SUM: if(s->n<2||!strcmp(f->relation->key,"温度")||!strcmp(f->relation->key,"年齢")||!strcmp(f->relation->key,"速度"))return false;x=sum;break;
 case UQ_AVERAGE: if(s->n<2)return false;x=sum/(long double)s->n;break;
 case UQ_MAX_VALUE: if(s->n<2)return false;x=max;break;
 case UQ_MIN_VALUE: if(s->n<2)return false;x=min;break;
 case UQ_RANGE: if(s->n<2)return false;x=max-min;break;
 case UQ_DIFFERENCE:
    if(s->n!=2)return false;
    x=base(f)-base(s->rows[1]);
    if((q->direction>0&&x<0)||(q->direction<0&&x>0)){*conflict=true;return false;}
    x=fabsl(x);break;
 case UQ_RATIO:
    if(s->n!=2||base(s->rows[1])==0)return false;
    x=base(f)/base(s->rows[1]);{
       int n=snprintf(value,512,"%.12Lg",x);return n>0&&n<512;
    }
 case UQ_MEDIAN:case UQ_MIDRANGE:case UQ_MAD:case UQ_POP_SD:case UQ_SAMPLE_SD:{
    if(s->n<2||s->n>UQ_MAX)return false;
    long double v[UQ_MAX],mean=0,m2=0,mad=0;
    for(size_t i=0;i<s->n;i++){
       v[i]=base(s->rows[i]);long double delta=v[i]-mean;
       mean+=delta/(long double)(i+1);m2+=delta*(v[i]-mean);
    }
    if(q->op==UQ_MEDIAN){
       for(size_t i=1;i<s->n;i++){long double y=v[i];size_t j=i;while(j&&v[j-1]>y){v[j]=v[j-1];j--;}v[j]=y;}
       x=s->n%2?v[s->n/2]:(v[s->n/2-1]/2+v[s->n/2]/2);
    }else if(q->op==UQ_MIDRANGE)x=min/2+max/2;
    else if(q->op==UQ_MAD){for(size_t i=0;i<s->n;i++)mad+=fabsl(v[i]-mean);x=mad/(long double)s->n;}
    else x=sqrtl(fmaxl(0,m2)/(long double)(q->op==UQ_SAMPLE_SD?s->n-1:s->n));
    if(!isfinite(x))return false;
    break;
 }
 case UQ_PERCENT_CHANGE:{
    if(s->n!=2||!strcmp(f->relation->key,"温度")||base(f)<=0)return false;
    x=100*(base(s->rows[1])-base(f))/base(f);
    if(!isfinite(x))return false;
    int n=snprintf(value,512,"%.12Lg%%",x);return n>0&&n<512;
 }
 default:return false;
 }
 return uq_render_number(q,f,x,value);
}
