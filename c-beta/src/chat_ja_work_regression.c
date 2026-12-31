/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 観測|x|y、予測|x（任意）。二変量の中心化オンライン更新。
   最小二乗回帰、相関、決定係数、残差平方和。
   外挿の明示、一定xの非識別を保持。 */
bool jw_regression(const JwInput*p,ChatBuf*b,bool*complete){
 long double x[JW_MAX],y[JW_MAX],predict[JW_MAX],mx=0,my=0,sxx=0,sxy=0,syy=0,min=INFINITY,max=-INFINITY;
 size_t n=0,np=0;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"観測")){
   if(r->n!=3||!jw_number(r->v[1],&x[n])||!jw_number(r->v[2],&y[n]))return true;
   long double dx=x[n]-mx,dy=y[n]-my;
   n++;mx+=dx/n;my+=dy/n;sxx+=dx*(x[n-1]-mx);sxy+=dx*(y[n-1]-my);syy+=dy*(y[n-1]-my);
   min=fminl(min,x[n-1]);max=fmaxl(max,x[n-1]);
  }else if(jw_is(r,"予測")){
   if(r->n!=2||!jw_number(r->v[1],&predict[np]))return true;
   np++;
  }else return true;
 }
 if(n<2||sxx<=0)return true;
 long double slope=sxy/sxx,intercept=my-slope*mx,ss=0;
 if(!isfinite(slope)||!isfinite(intercept))return true;
 for(size_t i=0;i<n;i++){long double d=y[i]-(my+slope*(x[i]-mx));ss+=d*d;}
 bool ok=cb_fmt(b,"最小二乗回帰（観測%zu点）\ny = %.12Lg x %+.12Lg\n傾き：%.12Lg\n切片：%.12Lg\n残差平方和：%.12Lg\n",n,slope,intercept,slope,intercept,ss);
 if(ok&&syy>0)ok=cb_fmt(b,"相関係数：%.12Lg\n決定係数：%.12Lg\n",sxy/sqrtl(sxx*syy),fmaxl(0,1-ss/syy));
 else if(ok)ok=cb_add(b,"目的変数が一定のため、相関係数・決定係数は未定義です。\n");
 for(size_t i=0;ok&&i<np;i++)ok=cb_fmt(b,"x=%.12Lg の予測値：%.12Lg%s\n",predict[i],my+slope*(predict[i]-mx),predict[i]<min||predict[i]>max?"（観測範囲外の外挿）":"");
 if(ok)ok=cb_add(b,"記述的な線形関係であり、因果関係や予測精度の保証ではありません。\n");
 *complete=ok;return ok;
}
