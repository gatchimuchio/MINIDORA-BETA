/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_formula.h"
bool jf_solve(const JfPlan*p,long double*out){
    if(!p->valid||!p->f)return false;
    const JfFormula*f=p->f;long double product=f->factor;
    for(size_t i=1;i<f->n;i++){
        if(i==p->target)continue;
        if(p->x[i]==0&&f->v[i].exp<0)return false;
        long double term=powl(p->x[i],f->v[i].exp),before=product;
        if((p->x[i]!=0&&term==0)||!isfinite(term))return false;
        product*=term;
        if((before!=0&&term!=0&&product==0)||!isfinite(product)||fabsl(product)>1e300L)return false;
    }
    if(!p->target)*out=product;
    else{
        if(product==0||f->v[p->target].exp==0)return false;
        long double base=p->x[0]/product;
        if(base<0||(base==0&&(p->x[0]!=0||f->v[p->target].exp<0))||!isfinite(base))return false;
        *out=powl(base,1.0L/f->v[p->target].exp);
        if(base!=0&&*out==0)return false;
    }
    if(!isfinite(*out)||*out<0||(f->v[p->target].positive&&*out<=0)||*out>1e100L||(*out!=0&&*out<1e-100L))return false;
    /* 物理的な巻数を非整数の逆解へ拡張しない。微小な浮動
       小数点誤差だけを許し、範囲外のカタログ解を返さない。 */
    if(f->v[p->target].dim==JF_TURNS){
        long double whole=roundl(*out);
        if(whole<1||whole>1e15L||fabsl(*out-whole)>1e-12L)return false;
        *out=whole;
    }
    return true;
}
static const char*unit_gap(JfDim d){const char*u=jf_unit(d);return u&&*u>='0'&&*u<='9'?" ":"";}
void ja_formula_free(JfAnswer*a){free(a->text);free(a->proof);free(a->value);*a=(JfAnswer){0};}
bool ja_formula_construct(const char*input,JfAnswer*a){
    JfPlan p;*a=(JfAnswer){0};if(!jf_parse(input,&p))return false;
    a->recognized=p.recognized;if(!p.valid)return true;
    long double x;if(!jf_solve(&p,&x))return true;
    const JfFormula*f=p.f;char value[128];
    /* Preserve sub-femto nonzero results; the ordinary quantity display
     * rounds small values to zero, which is unsuitable for SI formulas. */
    int n=snprintf(value,sizeof value,"%.15Lg%s%s",x,unit_gap(f->v[p.target].dim),jf_unit(f->v[p.target].dim));if(n<=0||(size_t)n>=sizeof value)return true;
    ChatBuf b={0},proof={0};bool ok=cb_fmt(&b,"%s＝%s\n\n使用式：%s\n入力（SI換算）：",f->v[p.target].label,value,f->notation)&&cb_fmt(&proof,"作用=%s / 式=%s / 適用条件=%s\n",f->name,f->notation,f->condition);
    for(size_t i=0;i<f->n&&ok;i++)if(i!=p.target){
        ok=cb_fmt(&b,"\n- %s＝%.15Lg%s%s",f->v[i].label,p.x[i],unit_gap(f->v[i].dim),jf_unit(f->v[i].dim))&&cb_fmt(&proof,"原文座標=%s / 原文=",f->v[i].label)&&cb_addn(&proof,p.input[i].a,jq_len(p.input[i]))&&cb_fmt(&proof," / SI換算=%.15Lg%s%s\n",p.x[i],unit_gap(f->v[i].dim),jf_unit(f->v[i].dim));
    }
    if(ok)ok=cb_fmt(&b,"\n適用条件：%s",f->condition)&&cb_fmt(&proof,"求解対象=%s / 値=%s\n",f->v[p.target].label,value);
    if(ok){a->text=cb_take(&b);a->proof=cb_take(&proof);a->value=chat_dup(value);ok=a->text&&a->proof&&a->value;}
    free(b.s);free(proof.s);
    if(!ok){ja_formula_free(a);return false;}
    a->complete=true;return true;
}
