/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 変数|x|y|..., 式|係数1|係数2|...|右辺。
   スケーリング付消去法。境界近傍の数値ランクは有限精度の
   条件付き結果として示す。元の式との残差検証を実行。 */
bool jw_linear(const JwInput*p,ChatBuf*b,bool*complete){
 long double a[JW_MAX][JW_COLS]={{0}},original[JW_MAX][JW_COLS]={{0}};char*id[JW_COLS];size_t n=0,m=0;
 for(size_t i=0;i<p->n;i++)if(jw_is(&p->row[i],"変数")){
  const JwRow*r=&p->row[i];if(n||r->n<2||r->n>=JW_COLS)return true;
  for(size_t j=1;j<r->n;j++){if(!jw_id_valid(r->v[j])||jw_id(id,n,r->v[j])!=n)return true;id[n++]=r->v[j];}
 }
 if(!n)return true;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(jw_is(r,"変数"))continue;
  if(!jw_is(r,"式")||r->n!=n+2)return true;
  long double scale=0;
  for(size_t j=0;j<=n;j++){if(!jw_number(r->v[j+1],&a[m][j]))return true;original[m][j]=a[m][j];if(j<n&&fabsl(a[m][j])>scale)scale=fabsl(a[m][j]);}
  if(scale==0){if(a[m][n]!=0){*complete=true;return cb_add(b,"係数が全て0で右辺が非零の式があります。解なし。\n");}}
  else for(size_t j=0;j<=n;j++)a[m][j]/=scale;
  m++;
 }
 if(!m)return true;
 size_t rank=0,pivot[JW_COLS];long double eps=1e-14L;
 for(size_t j=0;j<n&&rank<m;j++){
  size_t k=rank;
  for(size_t i=rank+1;i<m;i++)if(fabsl(a[i][j])>fabsl(a[k][j]))k=i;
  if(fabsl(a[k][j])<=eps)continue;
  for(size_t z=0;z<=n;z++){long double t=a[rank][z];a[rank][z]=a[k][z];a[k][z]=t;}
  long double divisor=a[rank][j];for(size_t z=j;z<=n;z++)a[rank][z]/=divisor;
  for(size_t i=0;i<m;i++)if(i!=rank){long double v=a[i][j];for(size_t z=j;z<=n;z++)a[i][z]-=v*a[rank][z];}
  pivot[rank++]=j;
 }
 for(size_t i=rank;i<m;i++){
  long double norm=0;for(size_t j=0;j<n;j++)norm=fmaxl(norm,fabsl(a[i][j]));
  if(norm<=eps&&fabsl(a[i][n])>eps){*complete=true;return cb_add(b,"数値消去の許容誤差1e-14の範囲で、式が両立しません。解なし。\n");}
 }
 if(rank<n){*complete=true;return cb_fmt(b,"数値ランク%zu / 変数%zu。許容誤差1e-14の範囲では一意解を確定できません。\n",rank,n);}
 long double x[JW_COLS],maxerr=0;
 for(size_t j=0;j<rank;j++)x[pivot[j]]=a[j][n];
 for(size_t i=0;i<m;i++){
  long double residual=-original[i][n],scale=fabsl(original[i][n]);
  for(size_t j=0;j<n;j++){long double term=original[i][j]*x[j];residual+=term;scale+=fabsl(term);}
  if(!isfinite(residual)||fabsl(residual)>1e-10L*fmaxl(1,scale))return true;
  maxerr=fmaxl(maxerr,fabsl(residual));
 }
 bool ok=cb_add(b,"連立一次方程式の数値解\n");
 for(size_t j=0;ok&&j<n;j++)ok=cb_fmt(b,"%s = %.12Lg\n",id[j],x[j]);
 if(ok)ok=cb_fmt(b,"元の式に代入した最大絶対残差：%.12Lg\n消去許容誤差1e-14。厳密有理数解ではありません。\n",maxerr);
 *complete=ok;return ok;
}
